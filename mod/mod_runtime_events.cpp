#include "../common/utf8.h"
#include "hudcover.h"
#include "charlooks.h"
#include "codepins.h"
#include "labpins.h"
#include "image.h"
#include "runtime_storystate.h"
#include "runtime_catchfeed.h"
#include "runtime_others.h"
#include "runtime_chargear.h"
#include "board.h"
#include "environment.h"
#include "serverinfo.h"
#include "gamelayout.h"
#include "../core/api.h"
#include "../common/fileio.h"
#include "../common/hash.h"
#include "worldgen.h"
#include "worldpost.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    void Runtime::tickTravel(uint64_t now){
        if(!config.travel||!sampler)return;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        // The native signature scan reads the image; do it once beside the game, never while confirming a move.
        if(!travelNativeTried){auto* sp=&*sampler;if(travelNativeJob.ready([sp]{return mod::join::nativeTeleport(*sp);})){
            travelNativeTried=true;try{travelTeleport=travelNativeJob.job.get();}
            catch(const std::exception& e){note((std::string("TRAVEL unavailable: ")+e.what()+"\n").c_str());health.refuse("travel","travel through the server page does not work here (the game's move call differs)",mod::nowMs());}}}
#endif
        if(travelMover){auto line=travelMover->tick(now);if(!line.empty()){note(("TRAVEL "+line).c_str());chatLines.emplace_back(travelMover->stage()==mod::join::Mover::Stage::Done?u"Travel complete.":u"Travel landing check failed. See the co-op log.");}}
        if(travelMenu)if(auto id=travelMenu->tick(inWorldNow(),now)){
            const bool busy=travelMover&&travelMover->stage()==mod::join::Mover::Stage::Settling;
            if(!busy){travelWanted=*id;travelVisit=false;travelNextPoll=0;chatLines.emplace_back(u"Asking the server for travel...");}}
        if(travelOpen&&!inWorldNow())travelOpen=false;
        if(travelOpen&&dialogReady()&&dialogApi->free()){
            travelOpen=false;
            if(now<travelLastAnswer||now-travelLastAnswer>(travelAnswer.on?mod::travel::FreshMs:mod::travel::OffPollMs+mod::travel::FreshMs)||!travelAnswer.read)chatLines.emplace_back(u"Travel: waiting for the server. Try P again.");
            else if(!travelAnswer.on)chatLines.emplace_back(u"Travel is off on this server.");
            else{if(!travelMenu)travelMenu=std::make_unique<mod::travel::Menu>(*dialogApi);travelMenu->start(travelAnswer.players,now);}}
        if(travelRead.valid()){
            if(travelRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            auto got=travelRead.get();
            if(!travelPending.empty()){
                auto granted=got.status==200?mod::travel::grant(got.body):std::nullopt;
                if(std::exchange(travelVisit,false)&&finder){   // from the finder's shelf: held at the place until the ground is there, as on the way to a job
                    const auto at=granted?travelDecision.visit(*granted,travelState(now),gameArea,now):std::nullopt;
                    if(at){const auto& me=cache.local.position;if(!finderFrom)finderFrom={me[0],me[2],me[1]};finder->movedFrom(true);finderMove={*at,now,now+12000,0,true};note("FINDER to that player\n");}
                    else{finder->say(got.status==429?"Not so soon after the last time. Try again in a moment.":granted?"That did not work: "+travelDecision.why()+".":"They cannot be visited right now.",now);
                        note(("FINDER not to that player: HTTP "+std::to_string(got.status)+(granted?" "+travelDecision.why():std::string())+"\n").c_str());}
                }else if(!granted){chatLines.emplace_back(got.status==429?u"Travel is cooling down.":u"Travel refused or the server did not answer.");note(("TRAVEL request refused: HTTP "+std::to_string(got.status)+"\n").c_str());}
                else{
                    std::vector<std::array<double,3>> positions;uint64_t manager=0;bool known=false;
                    if(sampler->readStrict(sampler->base+mod::game::DSConstructionPointManager::Slot,&manager,8)&&manager){
                        // Refuse a partially readable table: readTable's normal per-record fallback is for display only.
                        std::vector<uint8_t> raw(mod::structures::MaxRecords*mod::structures::Stride);
                        known=sampler->readStrict(manager+mod::structures::TableEnd-raw.size(),raw.data(),raw.size());
                        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
                        if(known){auto decoded=mod::travel::structures(raw,sampler->base,imageSize);known=bool(decoded);if(decoded)positions=std::move(*decoded);}}
                    auto plan=travelDecision.take(*granted,travelState(now),gameArea,now,positions,known&&travelEntity&&travelEntity==anchorNow().entity);
                    if(plan){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                        try{
                            mod::join::MoveApi api;auto* sp=&*sampler;auto v=std::make_shared<mod::vehicle::Reader>(*sampler);
                            api.porter=[sp]{return mod::join::readPorter(*sp);};
                            const unsigned limit=granted->cases;api.gameplay=[this,limit]{return mod::travel::ready(travelState(mod::nowUs()/1000),limit);};
                            api.riding=[v]()->std::optional<bool>{auto s=v->read(mod::nowUs());if(!s.available||!s.coherent)return {};return s.riding;};
                            api.teleport=travelTeleport;travelMover=std::make_unique<mod::join::Mover>(std::move(api));
                            note(("TRAVEL "+travelMover->start(*plan,now)).c_str());
                            if(travelMover->stage()!=mod::join::Mover::Stage::Settling)chatLines.emplace_back(u"Travel could not move this porter.");
                        }catch(const std::exception& e){note((std::string("TRAVEL unavailable: ")+e.what()+"\n").c_str());health.refuse("travel","travel through the server page does not work here (the game's move call differs)",mod::nowMs());chatLines.emplace_back(u"Travel is unavailable on this game build.");}
#else
                        chatLines.emplace_back(u"Travel native move unavailable in this build.");
#endif
                    }else{chatLines.emplace_back(u"Travel refused: "+mod::serverinfo::wide(travelDecision.why())+u".");note(("TRAVEL refused here: "+travelDecision.why()+"\n").c_str());}
                }
                travelPending.clear();
            }else{
                travelAnswer=got.status==200?mod::travel::parse(got.body):mod::travel::Answer{};travelLastAnswer=now;if(finder){finder->here(travelAnswer.here);
                    if(travelAnswer.read&&inWorldNow()){std::vector<mod::arrivals::One> there;   // from when he stands in the world himself: who came before that was here first
                        for(auto& h:travelAnswer.here)there.push_back({h.id,h.name});const auto said=arrivals.saw(there,silenced.ids(),keyName(config.playKey),now);if(!said.empty()){note(("ARRIVALS "+said+"\n").c_str());chatLines.emplace_back(mod::nametag::fromUtf8(said));}}}
                for(auto& line:travelAnswer.news)chatLines.emplace_back(line);
            }
        }
        if(now<travelNextPoll)return;
        auto at=serverAt();if(!at)return;
        if(travelMover&&travelMover->stage()==mod::join::Mover::Stage::Settling){travelWanted.clear();travelVisit=false;}
        travelPending=std::move(travelWanted);travelWanted.clear();
        if(!travelPending.empty()){travelDecision.request(travelPending,now);travelEntity=anchorNow().entity;}
        const auto data=mod::travel::body(travelState(now),travelPending);const auto a=*at;const auto token=config.strandToken;
        travelNextPoll=now+mod::travel::pollMs(travelAnswer,!travelPending.empty());
        travelRead=std::async(std::launch::async,[a,token,data]{return mod::strand::post(a.address,a.port,a.base+api::Travel,token,data,mod::strand::ConnectMs);});
    }
    bool Runtime::infoKeyFree() const {return keyFree(mod::serverinfo::Key);}
    void Runtime::tickChat(uint64_t now){
        if(!config.chat||!sampler)return;
        if(!chatHud){
#ifndef MOD_FAKE_NETWORK
            if(chatHudTried)return;
            auto* sp=&*sampler;if(!chatHudJob.ready([sp]{return mod::help::nativeApi(*sp);}))return;
            chatHudTried=true;
            try{chatHud=tongued(chatHudJob.job.get());}catch(const std::exception& e){note((std::string("CHAT unavailable: ")+e.what()+"\n").c_str());health.refuse("chat","text chat is not drawn here (the game's HUD differs); the quick chat wheel needs it too",mod::nowMs());return;}
#else
            mod::help::Api a;a.show=[this](const std::u16string&,const std::u16string& text,const mod::help::Place&){fakeTelop=text;return true;};a.hide=[this]{fakeTelop.clear();};chatHud=a;
#endif
        }
        if(!chatLink){
            auto at=serverAt();if(!at){note("CHAT unavailable: no server address\n");health.refuse("chat","text chat is not drawn here (the game's HUD differs); the quick chat wheel needs it too",mod::nowMs());config.chat=false;return;}
            const std::string target=at->base+api::Chat,token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            chatLink=std::make_unique<mod::chat::Link>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);return mod::chat::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::chat::Result{r.status,r.body};});
            hearing();chatLink->quiet(silenced.ids());
            mod::chat::Hud hud;hud.show=[this](const std::u16string& title,const std::u16string& text){return chatTyped(title,text);};hud.hide=[this]{chatTypedAway();};
            chatBox=std::make_unique<mod::chat::Box>(hud,mod::chat::nativeKeyboard(),[this](const std::string& line){chatLink->say(line);},[this](const std::string& row){note(row.c_str());});
            note(keyFree(mod::chat::Key)?"CHAT on: Y\n":"CHAT off: Y is another key of this game's config\n");
        }
        for(auto line:chatLink->takeColoured()){   // a line of the quick chat reaches everyone in his own language
            const auto body=line.text.size()>line.nameUnits+2?line.text.substr(line.nameUnits+2):std::u16string();
            for(unsigned i=1;i<=mod::quickchat::Count;++i)if(body==mod::quickchat::wideLine(i))line.text=line.text.substr(0,line.nameUnits+2)+feedWords(body);
            if(!chatHeard(line))chatLines.push_back(std::move(line));}
        std::vector<mod::chat::Press> scripted;
        if(commandWaiting(chatCommand)){
            auto text=takeCommand(chatCommand);std::istringstream in(text);std::vector<std::string> words;std::string w;while(in>>w)words.push_back(w);
            if(words.size()<2||words.back()!=mod::runStamp())note("CHAT ignored command for another process\n");
            else if(words[0]=="open")chatOpenCommand=true;
            else if(words[0]=="enter")scripted.push_back({mod::chat::Press::Enter,0});
            else if(words[0]=="esc")scripted.push_back({mod::chat::Press::Escape,0});
            else if(words[0]=="type"&&words.size()==3)for(char16_t c:unicode::units(words[1]))scripted.push_back({mod::chat::Press::Char,c==u'_'?u' ':c});
        }
        // Enter starts a line too, but the Enter that answers a dialogue, a list or somebody who speaks does not: only once none of them has been up for a moment.
        if(chatBox->typing()||menuOpenNow.load(std::memory_order_relaxed)||listKey.load(std::memory_order_relaxed)||flyingKey.load(std::memory_order_relaxed)||talkView()||spectating()||!inWorldNow()||(dialogApi&&!dialogApi->free()))chatBusyAt=now;
        const bool enter=chatEnterEdge.pressed(modKey(mod::chat::EnterKey),now)&&now>=chatBusyAt+mod::chat::EnterQuietMs;
        bool pressed=chatEdge.pressed(keyFree(mod::chat::Key)&&modKey(mod::chat::Key),now)||enter||chatOpenCommand;chatOpenCommand=false;
        const auto seen=chatLink->counters();
        if(pressed&&seen.reads&&!seen.on){chatLines.emplace_back(u"Text chat is off on this server.");pressed=false;}
        const bool active=pressed||chatBox->typing();
        const bool allowed=active&&inWorldNow()&&!spectating()&&!askUp()&&(!quickWheel||!quickWheel->open())&&(chatBox->typing()||!dialogApi||!config.testMode.on&&!config.serverInfo||dialogApi->free());
        chatBox->tick(pressed,mod::marker::keyDown(common::ownkeys::physical(mod::chat::Key))||mod::marker::keyDown(mod::chat::EnterKey)||mod::marker::keyDown(0x1b),allowed,scripted);
        chatTyping.store(chatBox->typing(),std::memory_order_relaxed);
    }
    void Runtime::tickQuickChat(uint64_t now){
        if(!config.quickChat||!sampler||!chatHud||!chatLink)return;
        if(!quickWheel){
            mod::quickchat::Hud hud;auto api=*chatHud;mod::help::Place place;place.y=360;
            // Drawn over the game where that works (overlay.h Wheel), else in the game's own caption.
            hud.show=[this,api,place](const std::u16string& title,const std::u16string& text){
                if(config.overlay&&cardsDrew&&mod::overlay::trouble().empty()){quickDrawn=true;cardsAt=0;return true;}
                return api.show(title,text,place);};
            hud.hide=[this,api]{if(std::exchange(quickDrawn,false))cardsAt=0;else api.hide();};
            quickNative=mod::quickchat::nativeInput();
            quickSerials=mod::grouppings::Serials(uint32_t(nonce()));
            quickWheel=std::make_unique<mod::quickchat::Wheel>(hud,[this](const std::string& row){note(row.c_str());});
            note(keyFree(mod::quickchat::Key)?"QUICKCHAT on: hold X (Y is text chat)\n":"QUICKCHAT off: X is another key of this game's config\n");
        }
        auto incoming=takeGroupSignals(SignalQueue::QuickChat);
        for(auto& n:incoming){
            if(n.kind!=ds::broadcast::SignalKind::QuickChat)continue;
            const unsigned phrase=unsigned(n.target);
            if(!quickBubbles.take(n.source,n.serial,phrase,now))continue;
            ++quickChatSignalsShown;
            const std::string name=n.name.empty()?"player "+std::to_string(n.source):n.name;
            const char* text=mod::quickchat::line(phrase);
            note(("QUICKCHAT from "+name+": "+(text?text:"?")+"\n").c_str());
        }
        const double dt=quickLastTick&&now>quickLastTick?std::clamp(double(now-quickLastTick)/1000.,0.001,0.2):0.05;
        quickLastTick=now;
        mod::quickchat::Input in;
        in.held=keyFree(mod::quickchat::Key)&&modKey(mod::quickchat::Key);
        if(padShared.enabled.load(std::memory_order_acquire)){
            std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;mod::pad::Keys k;
            if(padShared.player.sample(now,g,&k)){
                for(size_t i=0;i<k.count;++i){
                    if(k.vk[i]>='1'&&k.vk[i]<='8')in.digit=k.vk[i]-'0';
                    else if(k.vk[i]==0x1b)in.cancel=true;
                }
                in.mouseDx+=double(k.mouseX)*dt;in.mouseDy+=double(k.mouseY)*dt;
                if(g.rx||g.ry){in.stickX=double(g.rx)/32767.;in.stickY=double(g.ry)/32767.;}
            }
        }
        if(quickNative.pollMouseAndKeys){
            double ndx=0,ndy=0;unsigned ndigit=0;bool ncancel=false;
            quickNative.pollMouseAndKeys(ndx,ndy,ndigit,ncancel);
            in.mouseDx+=ndx;in.mouseDy+=ndy;
            if(!in.digit&&ndigit)in.digit=ndigit;
            if(ncancel)in.cancel=true;
        }
        if(quickWheel->open()){
            if(!in.digit)for(unsigned d=1;d<=mod::quickchat::Count;++d)if(mod::marker::keyDown('0'+d)){in.digit=d;break;}
            if(!in.cancel&&mod::marker::keyDown(0x1b))in.cancel=true;
        }
        if(in.stickX==0&&in.stickY==0&&quickNative.pollStick)quickNative.pollStick(in.stickX,in.stickY);
        const auto seen=chatLink->counters();
        if(quickOffEdge.pressed(in.held&&seen.reads&&!seen.quick,now))chatLines.push_back(mod::colours::Text(u"Text chat is off on this server."));
        const bool chatAllowed=!seen.reads||seen.quick;
        in.allowed=chatAllowed&&inWorldNow()&&!askUp()&&(!chatBox||!chatBox->typing())&&(!dialogApi||(!config.testMode.on&&!config.serverInfo)||dialogApi->free());
        const bool wasOpen=quickWheel->open();
        const unsigned picked=quickWheel->tick(now,in);
        digitsNow.store(quickWheel->open()||in.held,std::memory_order_relaxed);   // held: until the key is let go, the digit may still be down
        if(wasOpen!=quickWheel->open()&&quickNative.setActive)quickNative.setActive(quickWheel->open());
        if(picked){
            if(const char* text=mod::quickchat::line(picked)){
                chatLink->say(text);++quickChatSent;if(welcomeGuide)welcomeGuide->saw(mod::welcome::Say,now);
                note((std::string("QUICKCHAT sent: ")+text+"\n").c_str());
#ifndef MOD_MUTANT_QUICKCHAT_SIGNAL
                if(crowd&&cache.available){
                    if(crowd->client().signal(ds::broadcast::SignalKind::QuickChat,quickSerials.next(),picked,cache.local.position,now))++quickChatSignalsSent;
                    else note(crowd->client().online()?"QUICKCHAT signal not sent: at most one signal every 500 ms and 20 a minute\n":"QUICKCHAT signal not sent: offline\n");
                }
#endif
            }
        }
    }
    void Runtime::tickSpectate(uint64_t now){
        if(!config.spectate||!sampler)return;
        if(!spectateCamApi){
#ifndef MOD_FAKE_NETWORK
            if(spectateCamTried)return;
            auto* sp=&*sampler;if(!spectateCamJob.ready([sp]{return mod::spectate::nativeApi(*sp);}))return;
            spectateCamTried=true;
            try{spectateCamApi=spectateCamJob.job.get();note("SPECTATE camera API ready\n");}
            catch(const std::exception& e){note((std::string("SPECTATE unavailable: ")+e.what()+"\n").c_str());health.refuse("spectate","cannot watch a friend's delivery here (the game's camera calls differ)",mod::nowMs());return;}
#else
            mod::spectate::CameraApi api;
            auto* sp=&*sampler;const uint64_t vt=fake->base+0xff00;
            api.find=[sp,vt](uint64_t porter){return mod::spectate::findCamera(*sp,porter,vt);};
            api.alive=[sp,vt](uint64_t porter,uint64_t cam){return mod::spectate::verifyCamera(*sp,porter,cam,vt);};
            api.read=[sp](uint64_t cam){return mod::puppet::readEntityPose(*sp,cam);};
            api.write=[this,sp,vt](uint64_t porter,uint64_t cam,const mod::puppet::Transform& t){
                if(!mod::spectate::verifyCamera(*sp,porter,cam,vt))return false;
                if(cam<fake->base||cam-fake->base+0x104>fake->data.size())return false;
                fake->setEntityPose(size_t(cam-fake->base),t.position.data(),t.rotation.data());
                return true;
            };
            api.bodyPose=[sp](uint64_t body){return mod::puppet::readEntityPose(*sp,body);};
            spectateCamApi=std::move(api);
#endif
        }
#ifndef MOD_FAKE_NETWORK
        if(!spectateStackTried){
            auto* sp=&*sampler;
            if(!spectateStackJob.ready([this,sp]{return mod::spectate::nativeStackApi(*sp,[this]{return gameGate.thread()==currentThread();});}))return;
            spectateStackTried=true;
            try{spectateStackApi=spectateStackJob.job.get();note("SPECTATE camera stack ready: a pushed camera shows the watch\n");}
            catch(const std::exception& e){note((std::string("SPECTATE camera stack unavailable (free camera only): ")+e.what()+"\n").c_str());}
        }
#endif
        if(!spectateHudTried){
#ifndef MOD_FAKE_NETWORK
            auto* sp=&*sampler;if(!spectateHudJob.ready([sp]{return mod::help::nativeApi(*sp);}))return;
            spectateHudTried=true;
            try{spectateHud=tongued(spectateHudJob.job.get());}catch(const std::exception&){}
#else
            mod::help::Api a;a.show=[this](const std::u16string&,const std::u16string& text,const mod::help::Place&){fakeTelop=text;return true;};a.hide=[this]{fakeTelop.clear();};spectateHud=a;spectateHudTried=true;
#endif
        }
        if(!spectator){
            mod::spectate::HudCaption hud;
            // The overlay's line at the top says it (mod_runtime_cards.cpp); the game's own caption where the overlay cannot draw.
            mod::help::Api api;if(spectateHud)api=*spectateHud;mod::help::Place place;place.y=700;
            hud.show=[this,api,place](const std::u16string& title,const std::u16string& text){
                if(config.overlay&&mod::overlay::trouble().empty()){watchLine=mod::hudcover::plainLines(text);return true;}
                return api.show&&api.show(title,text,place);};
            hud.hide=[this,api]{if(!watchLine.empty()){watchLine.clear();return;}if(api.hide)api.hide();};
            spectator=std::make_unique<mod::spectate::Controller>(*spectateCamApi,mod::spectate::nativeInput(),std::move(hud),config.playerId,[this](const std::string& row){note(row.c_str());},spectateStackApi);
            note("SPECTATE ready: use roster watch or puppet.spectate (`spectate <relay id> <stamp>`), Esc returns\n");
        }
        if(commandWaiting(spectateCommand)){
            auto text=takeCommand(spectateCommand);
            auto cmd=mod::spectate::parseCommand(text,mod::runStamp());
            if(cmd.kind==mod::spectate::Command::Kind::Watch)spectateWatch(cmd.id);
            else if(cmd.kind==mod::spectate::Command::Kind::Stop)spectateStop("command");
            else if(cmd.kind==mod::spectate::Command::Kind::Orbit)spectator->orbit(cmd.dx,cmd.dy);
            else note("SPECTATE ignored malformed or foreign command\n");
        }
        auto anchor=anchorNow();
        mod::spectate::LocalContext local;
        local.allowed=inWorldNow()&&!(cache.local.flags&(ds::PrivateRoom|ds::Down|ds::Caught|ds::Passenger))&&!(chatBox&&chatBox->typing())&&!(travelMenu&&travelMenu->active())&&!(debugMenu&&debugMenu->open())&&!(infoScreen&&infoScreen->open());
        local.porter=anchor.entity;
        local.porterValid=anchor.entity&&anchor.pose.available;
        local.escPressed=spectateEscEdge.pressed(rawKeyDown(0x1b),now);
        std::vector<mod::spectate::Target> targets;
        targets.reserve(othersShown.size());
        for(const auto& s:othersShown){
            mod::spectate::Target t;
            t.id=s.id;
            t.visible=s.connected&&s.visible&&!(s.render.state.flags&ds::PrivateRoom)&&!inEvent;
            t.name=s.name;
            // A player drawn as a character: their Sam body is hidden, so the watch follows the character body.
            const uint64_t asCharacter=charBodyOf(s.id);
            t.body=asCharacter?asCharacter:otherBodies?otherBodies->entity(s.id):0;
            t.bodyAlive=t.body!=0&&t.visible;
            if(t.bodyAlive){
                uint64_t flags=0;
                const bool shownBody=sampler->read(t.body+mod::puppet::FlagsOffset,&flags,8)&&(flags&mod::puppet::FlagVisible)&&!(flags&mod::puppet::FlagSleeping);
                auto p=shownBody?mod::puppet::readEntityPose(*sampler,t.body):mod::Pose{};
                if(p.available&&p.coherent)t.pose=mod::puppet::transform(p);
                else t.bodyAlive=false;
            }
            t.yaw=s.render.state.yaw;
            targets.push_back(std::move(t));
        }
#ifdef MOD_MUTANT_SPECTATE_GONE
        if(spectator->active()&&std::none_of(targets.begin(),targets.end(),[&](const mod::spectate::Target& t){return t.id==spectator->target();})){
            mod::spectate::Target stale;stale.id=spectator->target();stale.body=spectator->targetBody();stale.visible=true;stale.bodyAlive=true;stale.name=spectator->targetName();
            stale.pose.position={0,0,0};stale.pose.rotation={1,0,0,0,1,0,0,0,1};
            targets.push_back(std::move(stale));
        }
#endif
        spectator->tick(local,targets);
        spectatingNow.store(spectator->active(),std::memory_order_relaxed);
        for(auto& line:spectator->takeNotices())spectateLines.push_back(std::move(line));
    }
    void Runtime::tickArea(){
#ifndef MOD_FAKE_NETWORK
        if(!sampler||config.provider!="game")return;
        if(!areaTried){areaTried=true;try{areaOf=mod::mapicons::nativeArea(*sampler);}catch(const std::exception& e){note((std::string("MAP area unknown: ")+e.what()+"\n").c_str());}}
        if(!areaOf)return;const uint32_t a=areaOf();if(a&&a!=gameArea){gameArea=a;note(("MAP area "+std::to_string(a)+"\n").c_str());}
        // Episode 1 reads 0 for the whole game: say so once (in the world, nothing known yet) so the missing "MAP area N" line is explained.
        else if(!a&&!gameArea&&!areaZeroNoted&&inWorldNow()){areaZeroNoted=true;note("MAP area unknown: the game reports area 0 here (episode 1 does; logged once, a later MAP area N line says when it becomes known)\n");}
#else
        if(fakeArea&&fakeArea!=gameArea){gameArea=fakeArea;note(("MAP area "+std::to_string(fakeArea)+"\n").c_str());}   // mod_test_set_area
#endif
    }
    void Runtime::tickPlayerMap(uint64_t now){
        if(!config.playerMap||!sampler)return;
        static mod::mapicons::Board board;   // the map's update reads it for as long as the game runs
        mapBoard=&board;
        if(!mapHooked&&inWorldNow()){mapHooked=true;
#ifndef MOD_FAKE_NETWORK
            try{mod::mapicons::install(*sampler,board);note("MAP on\n");}catch(const std::exception& e){note((std::string("MAP unavailable: ")+e.what()+"\n").c_str());health.refuse("player_map","the other players are not on your map here (the game's map differs); markers on the HUD still work",mod::nowMs());config.playerMap=false;return;}
#else
            note("MAP on\n");
#endif
        }
        if(!mapLink){
            auto at=serverAt();if(!at){note("MAP unavailable: no server address\n");health.refuse("player_map","the other players are not on your map here (the game's map differs); markers on the HUD still work",mod::nowMs());config.playerMap=false;return;}
            const std::string target=at->base+api::Map,token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            auto where=mapWhere;
            mapLink=std::make_unique<mod::mapicons::Link>([=]{std::string q;
                if(where->known.load(std::memory_order_relaxed)){std::ostringstream o;o<<"?x="<<where->x.load(std::memory_order_relaxed)<<"&y="<<where->y.load(std::memory_order_relaxed);if(auto a=where->area.load(std::memory_order_relaxed))o<<"&area="<<a;q=o.str();}
                auto r=mod::strand::get(address,port,target+q,token,mod::strand::ConnectMs);return mod::mapicons::Result{r.status,r.body};},board,std::to_string(config.playerId));
        }
        if(cache.available){mapWhere->x.store(float(cache.local.position[0]),std::memory_order_relaxed);mapWhere->y.store(float(cache.local.position[2]),std::memory_order_relaxed);mapWhere->area.store(gameArea,std::memory_order_relaxed);mapWhere->known.store(true,std::memory_order_relaxed);}
        const auto seen=mod::mapicons::stats();
        if(seen.updates!=mapNotedUpdates&&now>=mapNotedAt+5000){mapNotedUpdates=seen.updates;mapNotedAt=now;auto k=mapLink->counters();std::ostringstream o;
            o<<"MAP open: updates "<<seen.updates<<" taken "<<seen.taken<<" refused "<<seen.refused<<" map area "<<seen.shownArea<<" mode "<<seen.mode<<" porter area "<<gameArea<<" server on "<<k.on<<" players "<<k.shown<<"\n";note(o.str().c_str());}
        if(commandWaiting(mapCommand)){
            auto text=takeCommand(mapCommand);std::istringstream in(text);std::vector<std::string> w;std::string one;while(in>>one)w.push_back(one);
            if(w.size()<2||w.back()!=mod::runStamp())note("MAP ignored command for another process\n");
            else if(w[0]=="kind"&&w.size()==3){mod::mapicons::setKind(uint8_t(std::strtoul(w[1].c_str(),nullptr,0)));note(("MAP kind "+w[1]+"\n").c_str());}
            else if(w[0]=="hudkind"&&w.size()==3){const auto k=uint8_t(std::strtoul(w[1].c_str(),nullptr,0));mod::hudmarkers::setKind(k);note(("HUD markers kind "+w[1]+(mod::hudmarkers::safeKind(k)?"":" refused")+"\n").c_str());}
            // hudicon KIND|off: the far players' markers drawn with another kind's icon (hudmarkers.h); hudicons: the
            // game's icon items, once, read only; hudnames N: names over the nearest N far players (0: none).
            else if(w[0]=="hudicon"&&w.size()==3){const bool off=w[1]=="off";const unsigned long v=off?0:std::strtoul(w[1].c_str(),nullptr,0);
                const bool taken=(off||(v>0&&v<=0xff))&&mod::hudmarkers::setIconSource(uint8_t(v));
                note(("HUD markers icon "+w[1]+(taken?"":" refused")+"\n").c_str());}
            else if(w[0]=="hudicons"&&w.size()==2){for(auto& row:mod::hudmarkers::iconTableNow(*sampler))note(row.c_str());}
            else if(w[0]=="hudnames"&&w.size()==3){hudNames=std::min<size_t>(std::strtoul(w[1].c_str(),nullptr,10),mod::hudmarkers::MaxFarNames);note(("HUD names over "+std::to_string(hudNames)+" far players\n").c_str());}
            else if(w[0]=="clear")mapLink->setExtra({});
            else if(w[0]=="ring"&&w.size()==4&&cache.available){
                const double r=std::atof(w[1].c_str());const int n=std::min(std::atoi(w[2].c_str()),int(mod::mapicons::MaxIcons));std::vector<mod::mapicons::Icon> v;
                for(int i=0;i<n;++i){const double a=6.283185307*i/std::max(n,1);mod::mapicons::Icon k;k.x=float(cache.local.position[0]+r*std::cos(a));k.y=float(cache.local.position[2]+r*std::sin(a));k.z=float(cache.local.position[1]);k.area=gameArea;k.id=0x4d51000000000000ull+uint64_t(i);mod::mapicons::setName(k,"Test "+std::to_string(i+1));v.push_back(k);}
                mapLink->setExtra(std::move(v));note(("MAP test ring of "+w[2]+"\n").c_str());}
        }
    }
    mod::hudmarkers::Board& Runtime::pingBoard(){static mod::hudmarkers::Board b;return b;}
    void Runtime::tickHudMarkers(uint64_t now){
        const bool distant=config.playerHud&&mapBoard,pings=(config.groupPings||config.groupScan)&&crowd,watch=config.groupRoster&&crowd,help=config.groupSignals&&crowd;   // the others' scans on the pings' set
        if(!distant||!sampler||hudFailed)farNamesNow.clear();
        const bool jobsMarked=!jobMarksNow.empty()||jobMarked;   // a job's places (tickJobs), on the pings' set
        // The shot aim at other players' bodies needs the HUD's camera whatever marker features are on (shotaim.h): it asks for it here too,
        // for the case that none of the other callers of wantCamera runs.
        if(sampler&&!hudFailed)mod::hudmarkers::wantCamera(puppetWantCamera||groupPingPress.holding()||shotAimWantCamera||selfViewWantCamera);
        if(!mod::hudmarkers::hookNeeded(distant,pings,watch,help,jobsMarked,shotAimWantCamera||selfViewWantCamera,config.cargoLabels!="all"||labelsLab)||!sampler||hudFailed)return;
        static mod::hudmarkers::Board board;   // the HUD's job reads it for as long as the game runs
        if(!hudHooked&&inWorldNow()){hudHooked=true;
#ifndef MOD_FAKE_NETWORK
            try{mod::hudmarkers::attach(pingBoard());mod::hudmarkers::attachLabels(labelBoard());if(help)mod::hudmarkers::attachHelp(helpBoard());mod::hudmarkers::install(*sampler,board);note("HUD markers on\n");}
            catch(const std::exception& e){note((std::string("HUD markers unavailable: ")+e.what()+"\n").c_str());health.refuse("player_hud","far players are not marked on your HUD here (the game's HUD differs); the map still shows them",mod::nowMs());hudFailed=true;return;}
#else
            note("HUD markers on\n");
#endif
        }
        const auto watchMark=rosterMark();   // group_roster: the watched player's marker, with the pings' set (roster.h)
        if(pings||watchMark||rosterMarked||jobsMarked){auto marks=pings?groupPings.marks(now):std::vector<mod::hudmarkers::Mark>{};
            for(auto& m:jobMarksNow)if(marks.size()<mod::hudmarkers::MaxMarks)marks.push_back(m);jobMarked=!jobMarksNow.empty();
            rosterMarked=watchMark.has_value();if(watchMark)marks.push_back(*watchMark);
            if(marks.size()!=pingMarksNoted){pingMarksNoted=marks.size();note(("HUD pings: "+std::to_string(marks.size())+"\n").c_str());}
            if(config.groupScan&&groupScans){   // the others' scans: a BT where the same BT is in this game, if it is here
                auto scanned=groupScans->marks(now,[this](const ds::broadcast::ScanMark& k)->std::optional<std::array<double,3>>{
                    if(k.kind!=ds::broadcast::ScanMarkKind::Bt)return std::nullopt;
                    auto it=groupScanGazers.find(mod::groupscan::uuidKey(k.id));if(it==groupScanGazers.end())return std::nullopt;return it->second;});
                if(scanned.size()!=scanMarksNoted){scanMarksNoted=scanned.size();note(("HUD scan marks: "+std::to_string(scanned.size())+"\n").c_str());}
                for(auto& m:scanned)if(marks.size()<mod::hudmarkers::MaxMarks)marks.push_back(m);}
            pingBoard().publish(marks);
            const auto seen=mod::hudmarkers::stats();   // without far players: what the HUD took, as their line says it
            if(!distant&&seen.frames!=hudNotedFrames&&now>=hudNotedAt+10000){hudNotedFrames=seen.frames;hudNotedAt=now;std::ostringstream o;
                o<<"HUD markers: "<<marks.size()<<" pings, HUD frames "<<seen.frames<<" records added "<<seen.added<<" kept "<<seen.kept<<" icon "<<unsigned(mod::hudmarkers::iconSource())<<" restyled "<<seen.restyled<<"\n";note(o.str().c_str());}}
        if(!distant)return;
        mod::mapicons::Board::Picture p;mapBoard->read(p);
        // Drawn here: the players with a body, less those hidden for their distance (bodylod.h), which are far players.
        std::set<uint64_t> drawn;
        if(otherBodies){std::vector<std::pair<uint64_t,uint64_t>> bodies;for(auto& s:othersShown)bodies.push_back({s.id,otherBodies->entity(s.id)});
            for(auto id:mod::bodylod::drawn(bodies,bodyLod))drawn.insert(mod::hudmarkers::iconId(id));}
        for(const auto id:unseenFoes())drawn.insert(mod::hudmarkers::iconId(id));   // left out as if they were
        std::optional<std::array<double,3>> here;if(cache.available)here=std::array<double,3>{cache.local.position[0],cache.local.position[2],cache.local.position[1]};
        auto marks=mod::hudmarkers::marks(p,gameArea,drawn,here?&*here:nullptr,mod::hudmarkers::MaxMarks);board.publish(marks);
        if(hudNames)farNamesNow=mod::hudmarkers::farNames(p,marks,hudNames);else farNamesNow.clear();
        const auto seen=mod::hudmarkers::stats();
        if(seen.frames!=hudNotedFrames&&now>=hudNotedAt+10000){hudNotedFrames=seen.frames;hudNotedAt=now;std::ostringstream o;
            o<<"HUD markers: "<<marks.size()<<" far players ("<<drawn.size()<<" drawn as bodies), HUD frames "<<seen.frames<<" records added "<<seen.added<<" kept "<<seen.kept
             <<" icon "<<unsigned(mod::hudmarkers::iconSource())<<" restyled "<<seen.restyled<<" names "<<farNamesNow.size()<<"\n";note(o.str().c_str());}
    }
    mod::mapicons::Board& Runtime::pinsBoard(){static mod::mapicons::Board b;return b;}
    mod::mapicons::Board& Runtime::rawPinsBoard(){static mod::mapicons::Board b;return b;}
    mod::hudmarkers::Board& Runtime::caseBoard(){static mod::hudmarkers::Board b;return b;}
    void Runtime::tickGroupMarkers(uint64_t now){
        if(!config.groupMarkers||!sampler)return;
#ifdef MOD_FAKE_NETWORK
        if(fakeArea)gameArea=fakeArea;
#endif
        if(!pinsHooked&&inWorldNow()){
            if(config.playerMap&&!mapHooked)return;   // player_map installs the map's hook this tick
#ifndef MOD_FAKE_NETWORK
            if(!mod::mapicons::installed()){
                static mod::mapicons::Board none;   // no players: player_map is off
                try{mod::mapicons::install(*sampler,none);}catch(const std::exception& e){note((std::string("PINS unavailable: ")+e.what()+"\n").c_str());health.refuse("group_markers","your friends' map pins are not shown here (the game's map differs)",mod::nowMs());config.groupMarkers=false;return;}}
#endif
            mod::mapicons::attach(pinsBoard(),mod::groupmarkers::DefaultKind);pinsHooked=true;
            note("PINS on: the others' map markers on this map, this player's said to the server\n");
        }
        if(!pinsLink){
            auto at=serverAt();if(!at){note("PINS unavailable: no server address\n");health.refuse("group_markers","your friends' map pins are not shown here (the game's map differs)",mod::nowMs());config.groupMarkers=false;return;}
            const std::string target=at->base+api::Pins,token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;auto where=pinsWhere;
            pinsLink=std::make_unique<mod::groupmarkers::Link>(
                [=]{std::string q;
                    if(where->known.load(std::memory_order_relaxed)){std::ostringstream o;o<<"?x="<<where->x.load(std::memory_order_relaxed)<<"&y="<<where->y.load(std::memory_order_relaxed);if(auto a=where->area.load(std::memory_order_relaxed))o<<"&area="<<a;q=o.str();}
                    auto r=mod::strand::get(address,port,target+q,token,mod::strand::ConnectMs);return mod::groupmarkers::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::groupmarkers::Result{r.status,r.body};},
                config.caseMarkers&&config.playerMap?rawPinsBoard():pinsBoard());   // the story cases' pins are added to it each tick
        }
        if(cache.available){pinsWhere->x.store(float(cache.local.position[0]),std::memory_order_relaxed);pinsWhere->y.store(float(cache.local.position[2]),std::memory_order_relaxed);pinsWhere->area.store(gameArea,std::memory_order_relaxed);pinsWhere->known.store(true,std::memory_order_relaxed);}
        // Lab: "place X Y Z GROUP POINT" puts a pin of this player's own with the game's own set (the call the map menu makes,
        // game axes), "remove GROUP" removes his pins of that group with the game's own remove: a player's own pins, as if
        // placed on the map, for an unattended test. The game's routines are checked first (beside the game, once).
        if(commandWaiting(pinsCommand)){
            auto text=peekCommand(pinsCommand);std::istringstream in(text);std::vector<std::string> w;std::string one;while(in>>one)w.push_back(one);
            const bool native=!w.empty()&&(w[0]=="place"||w[0]=="remove")&&w.back()==mod::runStamp();
#ifndef MOD_FAKE_NETWORK
            if(native&&!pinsApiTried){auto* sp=&*sampler;if(!pinsApiJob.ready([sp]{return mod::marker::nativeApi(*sp);}))return;   // the file waits for the check
                pinsApiTried=true;try{pinsApi=pinsApiJob.job.get();}catch(const std::exception& e){note((std::string("PINS lab: the game's marker routines are not usable: ")+e.what()+"\n").c_str());}}
#endif
            takeCommand(pinsCommand);
            if(w.size()<2||w.back()!=mod::runStamp())note("PINS ignored command for another process\n");
            else if(w[0]=="kind"&&w.size()==3){mod::mapicons::setAttachedKind(uint8_t(std::strtoul(w[1].c_str(),nullptr,0)));note(("PINS kind "+w[1]+"\n").c_str());}
            else if(native&&!pinsApi)note("PINS lab: no marker routines\n");
            else if(w[0]=="place"&&w.size()==7&&inWorldNow()){
                const std::array<float,3> at{std::strtof(w[1].c_str(),nullptr),std::strtof(w[2].c_str(),nullptr),std::strtof(w[3].c_str(),nullptr)};
                const unsigned g=unsigned(std::strtoul(w[4].c_str(),nullptr,10)),p=unsigned(std::strtoul(w[5].c_str(),nullptr,10));
                if(g<mod::marker::Groups&&p<mod::marker::Points&&std::isfinite(at[0])&&std::isfinite(at[1])&&std::isfinite(at[2])){pinsApi->set(at,uint8_t(g),uint8_t(p));note(("PINS lab: placed group "+w[4]+" point "+w[5]+"\n").c_str());}
                else note("PINS lab: place refused\n");}
            else if(w[0]=="remove"&&w.size()==3&&inWorldNow()){
                const unsigned g=unsigned(std::strtoul(w[1].c_str(),nullptr,10));unsigned n=0;
                for(unsigned k=0;k<mod::marker::Points;++k){   // one at a time, read again after each: a removal closes the gap in a route
                    bool found=false;for(auto& r:pinsApi->read())if(r.used&&r.group==g&&!mod::marker::stamped(r.position)){pinsApi->remove(r.index);++n;found=true;break;}
                    if(!found)break;}
                note(("PINS lab: removed "+std::to_string(n)+" of group "+w[1]+"\n").c_str());}
            else note("PINS lab: command not taken\n");}
        {const auto m=mod::mapicons::stats();
         if(m.updates!=pinsMapNoted&&now>=pinsMapNotedAt+5000){pinsMapNoted=m.updates;pinsMapNotedAt=now;std::ostringstream o;
             o<<"PINS map open: updates "<<m.updates<<" pins taken "<<m.attachedTaken<<" refused "<<m.attachedRefused<<" map area "<<m.shownArea<<" porter area "<<gameArea<<"\n";note(o.str().c_str());}}
        // His own pins: only in the world (a menu or a load says nothing), at most once per LookMs.
        if(now<pinsLookAt+mod::activeTimers().groupMarkersLookMs||!inWorldNow())return;
        pinsLookAt=now;
        std::vector<mod::marker::Record> records;
#ifndef MOD_FAKE_NETWORK
        records=mod::marker::readRecords(*sampler,sampler->base+0x7bfd940);
#else
        if(fakeUserMarkers)records=*fakeUserMarkers;
#endif
        auto mine=pinsOwn.update(records,gameArea);if(!mine)return;
        if(mine->size()!=pinsMine){pinsMine=mine->size();note(("PINS own: "+std::to_string(pinsMine)+"\n").c_str());}
        if(auto body=pinsOutbox.due(*mine,now))pinsLink->offer(std::move(*body));
        const auto k=pinsLink->counters();
        if(k.shown!=pinsNotedShown&&now>=pinsNotedAt+5000){pinsNotedShown=k.shown;pinsNotedAt=now;std::ostringstream o;
            o<<"PINS shown: "<<k.shown<<" of "<<k.players<<" players (server on "<<k.on<<", reads "<<k.reads<<", said "<<k.posts<<", refused "<<k.refused<<", last "<<k.lastStatus<<")\n";note(o.str().c_str());}
    }
    // The cases of this game's shared story orders: a mark over each one on the ground near the porter, a pin for each
    // ground case on the map, and what each friend carries written on his own HUD marker (casemarkers.h). Nothing is made
    // in the game; with player_hud or player_map off the corresponding half draws nothing.
    void Runtime::tickCaseMarkers(uint64_t now){
        if(!config.caseMarkers){
            caseMarksNow.clear();casePinsNow.clear();caseNamesNow.clear();caseFriendNames.clear();
            if(config.playerHud)caseBoard().publish(std::vector<mod::hudmarkers::Mark>{});
            return;}
        if(now<caseMarkersAt+250)return;   // four looks a second: the ledger changes no faster
        caseMarkersAt=now;
        const bool on=caseCore!=nullptr;
        const bool hud=on&&config.playerHud,map=on&&config.playerMap;
        // The map's second icon set: the group's pins (when group_markers is on) and one for each ground case. The group's
        // link writes to a board of its own while the story cases' pins are on, so this must run even before the ledger
        // has anything: the group's pins still reach the map. Published only when the set changes.
        auto publishPins=[&](const std::vector<mod::casemarkers::Pin>& pins){
            if(!config.groupMarkers&&!casePinsAttached){mod::mapicons::attach(pinsBoard(),mod::groupmarkers::DefaultKind);casePinsAttached=true;}
            std::vector<mod::mapicons::Icon> icons;
            if(config.groupMarkers){mod::mapicons::Board::Picture p;rawPinsBoard().read(p);icons.assign(p.icons.begin(),p.icons.begin()+p.count);}
            for(auto& pin:pins){mod::mapicons::Icon n;n.x=float(pin.at[0]);n.y=float(pin.at[1]);n.z=float(pin.at[2]);n.area=pin.area;n.id=pin.key;
                const size_t k=std::min(pin.label.size(),mod::mapicons::NameChars);std::memcpy(n.name,pin.label.data(),k*sizeof(char16_t));n.name[k]=0;icons.push_back(n);}
            uint64_t sig=common::Fnv64ShortBasis;
            auto mix=[&](const void* v,size_t n){sig=common::fnv1a64Bytes(v,n,sig);};
            for(auto& n:icons){mix(&n.id,8);mix(&n.x,4);mix(&n.y,4);mix(&n.z,4);mix(&n.area,4);mix(n.name,sizeof n.name);}
            if(sig!=casePinsSignature){casePinsSignature=sig;pinsBoard().publish(icons);}};
        if(!on){
            caseMarksNow.clear();casePinsNow.clear();caseNamesNow.clear();caseFriendNames.clear();
            if(config.playerHud)caseBoard().publish(std::vector<mod::hudmarkers::Mark>{});
            if(config.caseMarkers&&config.playerMap)publishPins({});
            return;}
        auto swapAxes=[](const std::array<double,3>& a){return std::array<double,3>{a[0],a[2],a[1]};};
        mod::casemarkers::Input in;
        for(auto m:storyCases.underWay())in.orders.insert(m);
        in.numbers=caseOrderNumbers;
        if(cache.available){in.porter=swapAxes({cache.local.position[0],cache.local.position[1],cache.local.position[2]});   // the cache keeps adapter axes (y up); the cases and the HUD use the game's (z up)
            in.porterKnown=true;}
        // The name of a case's holder or owner: the story state names players by party, the ledger gives a holder's name.
        {std::shared_ptr<const StorySnapshot> view;
         {std::lock_guard<std::mutex> guard(storyViewLock);view=storyView;}
         for(auto& c:caseCore->units()){
             if(!c.holder.empty()&&!c.holderName.empty())in.names[c.holder]=mod::serverinfo::wide(c.holderName);
             if(view&&!c.owner.empty()){
                 auto it=view->state.players.find(int64_t(world::storystate::partyOf(c.owner)));
                 if(it!=view->state.players.end()&&!it->second.name.empty())in.names[c.owner]=mod::serverinfo::wide(it->second.name);}}}
        for(auto& c:caseCore->units()){
            mod::casemarkers::Case x;x.id=c.id;x.where=c.where;x.holder=c.holder;x.holderName=c.holderName;x.owner=c.owner;x.mine=!caseAccount.empty()&&c.holder==caseAccount;
            x.mission=c.mission;x.unit=c.unit;x.area=c.area;x.at=swapAxes(c.at);   // the ledger's wire place -> the game's axes
            in.cases.push_back(std::move(x));}
        // The other players' HUD markers that exist now (far players on the map, not those drawn as bodies): their names
        // and places, so a case one of them carries is written on his marker, never given a marker of its own.
        std::map<uint64_t,std::array<double,3>> friendAt;std::map<uint64_t,uint64_t> friendPlayer;std::map<uint64_t,std::u16string> friendName;
        if(map&&mapBoard){
            mod::mapicons::Board::Picture p;mapBoard->read(p);
            std::set<uint64_t> drawn;
            if(otherBodies){std::vector<std::pair<uint64_t,uint64_t>> bodies;for(auto& s:othersShown)bodies.push_back({s.id,otherBodies->entity(s.id)});
                for(auto id:mod::bodylod::drawn(bodies,bodyLod))drawn.insert(mod::hudmarkers::iconId(id));}
        for(const auto id:unseenFoes())drawn.insert(mod::hudmarkers::iconId(id));   // left out as if they were
            for(uint32_t i=0;i<p.count&&i<mod::mapicons::MaxIcons;++i){const auto& n=p.icons[i];
                if(gameArea&&n.area&&n.area!=gameArea)continue;
                if(drawn.count(n.id))continue;   // shown as a body: his tag is there already
                mod::casemarkers::Friend f;f.key=(n.id&0xffffffffffffull)|0x4855000000000000ull;f.id=std::to_string(n.relayId);f.name=std::u16string(n.name);
                in.friends.push_back(f);friendAt[f.key]={n.x,n.y,n.z};friendPlayer[f.key]=n.relayId;friendName[f.key]=f.name;}}
        auto r=caseTracker.update(in);
        for(auto& line:mod::casemarkers::changeLines(r,caseMarksLogged))note((line+"\n").c_str());
        if(hud)caseMarksNow=std::move(r.ground);else caseMarksNow.clear();
        if(map)casePinsNow=std::move(r.pins);else casePinsNow.clear();
        caseNamesNow.clear();caseFriendNames.clear();
        if(hud){
            std::vector<mod::hudmarkers::Mark> marks;
            for(auto& m:caseMarksNow){mod::hudmarkers::Mark k;k.x=float(m.at[0]);k.y=float(m.at[1]);k.z=float(m.at[2]);k.id=m.key;marks.push_back(k);
                mod::hudmarkers::FarName f;f.key=m.key;f.at={m.at[0],m.at[1],m.at[2]+mod::hudmarkers::NameHeight};f.name=m.label;caseNamesNow.push_back(std::move(f));}
            caseBoard().publish(marks);mod::hudmarkers::attachCases(caseBoard());}
        if(!hud)caseBoard().publish(std::vector<mod::hudmarkers::Mark>{});
        if(hud)for(auto& t:r.friends){
            auto at=friendAt.find(t.key);if(at==friendAt.end())continue;
            mod::hudmarkers::FarName f;f.key=t.key;f.at={at->second[0],at->second[1],at->second[2]+mod::hudmarkers::NameHeight};
            auto n=friendName.find(t.key);f.name=n!=friendName.end()&&!n->second.empty()?n->second+u" "+t.text:t.text;
            auto pl=friendPlayer.find(t.key);f.player=pl==friendPlayer.end()?0:pl->second;caseFriendNames.push_back(std::move(f));}
        if(map)publishPins(casePinsNow);
    }
    void Runtime::tickBoard(uint64_t now){
        if(!config.groupBoard||!sampler)return;
        if(!deliveryBoard){
            auto at=serverAt();if(!at)return;
#ifndef MUTANT_BOARD_BASE
            const std::string target=at->base+api::Board;
#else
            const std::string target=api::Board;
#endif
            const auto token=config.strandToken;const auto a=*at;
            deliveryBoard=std::make_unique<mod::board::Link>(
                [a,target,token]{auto r=mod::strand::get(a.address,a.port,target,token,mod::strand::ConnectMs);return mod::board::Result{r.status,r.body};},
                [a,target,token](const std::string& body){auto r=mod::strand::post(a.address,a.port,target,token,body,mod::strand::ConnectMs);return mod::board::Result{r.status,r.body};});
            note("BOARD on: deliveries on the server/player page (P)\n");}
        if(now<boardAt+mod::activeTimers().boardReadMs||!inWorldNow())return;
        boardAt=now;
        if(auto snapshot=mod::board::read(*sampler,orderSnap.table(*sampler,sampler->base,now)))deliveryBoard->publish(*snapshot);
    }
    // What the server says of itself, beside the game. With player_stats: the leaderboards too, with the notice token (playerstats.h); both reads within WaitMs.
    std::future<mod::strand::Fetched> Runtime::policyRead(const ServerAt& a) const {
#ifndef MUTANT_SERVERINFO_BASE
        const std::string target=a.base+api::Policy;
#else
        const std::string target=api::Policy;
#endif
        return std::async(std::launch::async,[a,target,token=config.playerStats?config.strandToken:std::string()]{
            auto policy=mod::strand::get(a.address,a.port,target,std::string(),token.empty()?mod::strand::ConnectMs:mod::playerstats::ReadMs);
            if(policy.status==200&&!token.empty()){
                auto stats=mod::strand::get(a.address,a.port,a.base+api::Stats,token,mod::playerstats::ReadMs);
                if(stats.status==200)policy.body=mod::playerstats::withLeaderboard(policy.body,stats.body);
            }
            return policy;});}
    void Runtime::tickServerInfo(uint64_t now){
        if((!config.serverInfo&&!config.groupBoard)||!sampler||!dialogReady())return;
        if(!infoScreen){
            mod::serverinfo::Fetch fetch;
            if(config.travel)fetch.travel=[this]{travelOpen=true;};
            if(auto at=serverAt()){
                fetch.start=[this,a=*at]{infoRead=policyRead(a);};
                fetch.poll=[this]()->std::optional<std::string>{
                    if(!infoRead.valid()||infoRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return std::nullopt;
                    auto got=infoRead.get();return got.status==200?got.body:std::string();};
            }
            infoScreen=std::make_unique<mod::serverinfo::Screen>(*dialogApi,fetch,[this](const std::string& row){note(row.c_str());});
            note(infoKeyFree()?"SERVERINFO on: P\n":"SERVERINFO off: P is another key of this game's config\n");
        }
        mod::serverinfo::Facts f;f.server=!config.onlineServer.empty();
        for(auto& s:othersShown)if(s.visible&&!s.name.empty()){f.nearby.push_back(s.name);f.nearbyColours.push_back(playerColour(s.id));}
        if(deliveryBoard)f.deliveries=deliveryBoard->picture();
        infoScreen->tick(infoEdge.pressed(infoKeyFree()&&!groupMenuTakes(mod::groupmenu::Menu::Page::Players)&&modKey(mod::serverinfo::Key),now),inWorldNow()&&!(travelMenu&&travelMenu->active()),f,now);
    }
    std::optional<std::array<double,3>> Runtime::labelPoint(uint64_t body) {
        uint64_t flags=0;if(!body||!sampler->read(body+mod::gear::Flags,&flags,8)||!(flags&mod::gear::FlagVisible))return std::nullopt;
        auto pose=mod::puppet::readEntityPose(*sampler,body);if(!(pose.available&&pose.coherent))return std::nullopt;
        std::array<double,3> at=pose.position;at[2]+=charTagLift(body)*bodySize(body);return at;   // 2.1 m on a Sam body; a character body's own head height (charlooks.h)
    }
    void Runtime::makeTags(mod::nametag::Api api) {
        nameTags=std::make_unique<mod::nametag::Tags>(std::move(api),[this](uint64_t body){return labelPoint(body);},[this](const std::string& row){note(row.c_str());});
    }
    uint32_t Runtime::playerColour(uint64_t id) const {return config.playerColours&&playerColours?playerColours->get(id):0;}
    void Runtime::tickPlayerColours(){
        if(!config.playerColours)return;
        if(playerColours){auto now=playerColours->roster();if(now!=coloursLogged){coloursLogged=std::move(now);note(mod::colours::describe(coloursLogged).c_str());}return;}
        if(auto at=serverAt()){
            const auto target=at->base+api::Colours,token=config.strandToken;const auto address=at->address;const auto port=at->port;
            playerColours=std::make_unique<mod::colours::Link>([=]{auto r=mod::strand::get(address,port,target,token,mod::strand::ConnectMs);return mod::colours::Result{r.status,r.body};});
        }
    }
    // In a shoot-out nobody is told where the others are: neither a name over them nor a mark on the display (docs/design/shootout.md).
    std::set<uint64_t> Runtime::unseenFoes() const {
        std::set<uint64_t> v;const auto* run=jobGlue&&jobGlue->shoots()?jobGlue->runner():nullptr;
        if(run&&run->state()==mod::jobs::State::Running)for(const auto id:run->players())if(run->foe(id))v.insert(id);
        // Hide and seek: nobody at all is told of the others.
        if(const auto* hides=jobGlue?jobGlue->runner():nullptr;hides&&hides->chaseNow().hide)for(const auto id:hides->players())if(id!=jobGlue->self())v.insert(id);
        return v;}
    void Runtime::tickTag(const mod::puppet::Anchor& anchor) {
        const bool bodyTags=tagTest||config.partnerTag;   // far players' names (farNamesNow) are a lab test of their own
        if(!bodyTags&&farNamesNow.empty()&&caseNamesNow.empty()&&caseFriendNames.empty()){if(nameTags)nameTags->tick(false,{});return;}
#ifndef MOD_FAKE_NETWORK
        if(!nameTags&&!tagTried){auto* sp=&*sampler;if(!tagJob.ready([sp]{return mod::nametag::nativeApi(*sp);}))return;
            tagTried=true;
            try{makeTags(tagJob.job.get());}
            catch(const std::exception& e){note((std::string("TAG unavailable: ")+e.what()+"\n").c_str());health.refuse("partner_tag","no names above other players here (the game's name tag code differs)",mod::nowMs());}}
#else
        // The fake world's HUD: the records the mod registered, by handle.
        if(!nameTags){mod::nametag::Api api;
            api.create=[this](const std::u16string& name,const std::array<double,3>& at)->uint64_t{fakeLabels[fakeLabelNext+=0x40]={name,at};return fakeLabelNext;};
            api.move=[this](uint64_t r,const std::array<double,3>& at){fakeLabels.at(r).at=at;};
            api.remove=[this](uint64_t r){fakeLabels.erase(r);};
            makeTags(std::move(api));}
#endif
        if(!nameTags)return;
        if(anchor.entity!=tagPorter){if(tagPorter)nameTags->forget("world changed");tagPorter=anchor.entity;}
        std::vector<mod::nametag::Named> named;
        // Every other player whose body exists (key: the player's id), with the name that player sent.
        if(bodyTags&&otherBodies)for(auto& n:mod::others::labels(othersShown,*otherBodies,[this](uint64_t id)->uint64_t{return charTagBody(id);}))named.push_back(std::move(n));
        if(const auto foes=unseenFoes();!foes.empty())named.erase(std::remove_if(named.begin(),named.end(),[&](const auto& n){return foes.count(n.key)!=0;}),named.end());
        for(auto& n:named)if(n.body)n.body=mod::charlooks::tagBody(n.body,charTagBody(n.key));   // a player drawn as a character: the tag on that body
        if(finder&&finder->standing())for(auto& n:named)if(n.body&&n.key)if(const auto p=finder->standing()->marks.find(n.key);p!=finder->standing()->marks.end())n.name=u"["+feedWords(mod::nametag::fromUtf8(p->second))+u"] "+n.name;   // the mark of his crew
        // Everybody's porter level, and the place of the three best of the week (the finder reads both from the server).
        if(finder&&finder->standing())for(auto& n:named)if(n.body&&n.key)if(const auto p=finder->standing()->here.find(n.key);p!=finder->standing()->here.end())n.name+=u"  "+feedWords(mod::nametag::fromUtf8("Lv "+std::to_string(porterlevel::level(p->second))));
        if(finder&&finder->standing())for(auto& n:named)if(n.body&&n.key)if(const auto p=finder->standing()->sides.find(n.key);p!=finder->standing()->sides.end())n.name+=u"  "+feedWords(mod::nametag::fromUtf8(mod::jobclient::rankText(p->second)));   // what his side calls him
        if(finder&&finder->week())for(auto& n:named)if(n.body&&n.key)if(const auto m=mod::jobclient::medalOf(finder->week(),n.key);!m.empty())n.name+=u" ("+feedWords(mod::nametag::fromUtf8(m))+u")";
        // group_roster: the watched player's name marked on his tag (roster.h).
        if(roster&&roster->watching())for(auto& n:named)if(n.key==roster->watching()&&n.body)n.name=u">> "+n.name+u" <<";
        // group_signals: each player's blood and stamina after his name, from his presence (groupsignals.h).
        if(config.groupSignals&&crowd){std::set<uint64_t> kept;const uint64_t at=mod::nowMs();
            for(auto& n:named)for(auto& o:othersShown)if(o.id==n.key&&n.body){kept.insert(o.id);
                auto v=mod::groupsignals::vitalsOf(o.render.state.health,o.render.state.stamina);n.name=groupTags.text(o.id,at,n.name,v?&*v:nullptr);
                auto& was=groupTagLogged[o.id];if(was!=n.name){was=n.name;std::string t;for(auto ch:n.name)t+=ch>=0x20&&ch<0x7f?char(ch):'?';note(("SIGNALS tag "+std::to_string(o.id)+": "+t+"\n").c_str());}}
            groupTags.keep(kept);for(auto it=groupTagLogged.begin();it!=groupTagLogged.end();)it=kept.count(it->first)?std::next(it):groupTagLogged.erase(it);}
        // quick_chat: a player's recent quick-chat line shown on his name tag for 5 s (quickchat.h).
        if(config.quickChat&&crowd){std::set<uint64_t> kept;const uint64_t at=mod::nowMs();
            for(auto& n:named)if(n.body&&n.key){kept.insert(n.key);
                if(auto phrase=quickBubbles.active(n.key,at))n.name+=u": "+feedWords(mod::quickchat::wideLine(*phrase));}
            quickBubbles.keep(kept);}
        // The nearest far players (not drawn here) at their place on the map, after the bodies in the limit's choice
        // since they are farther (hudmarkers::farNames; key: the mark's id).
        for(auto& f:farNamesNow)named.push_back({f.key,0,f.name,f.at,playerColour(f.player)});
        // The cases of this game's shared story orders on the ground (casemarkers.h), and what a friend on the HUD carries
        // written on his own marker: labels of their own, never a marker of a player.
        for(auto& f:caseNamesNow)named.push_back({f.key,0,f.name,f.at,0});
        for(auto& f:caseFriendNames)named.push_back({f.key,0,f.name,f.at,playerColour(f.player)});
        for(auto& n:named)if(n.body)n.colour=playerColour(n.key);
        // While the game shows its list of orders, no name stands on it (nametag.h overList).
#ifndef MOD_FAKE_NETWORK
        if(!named.empty()&&anchor.entity&&mod::uinative::trackerShown(*sampler,sampler->base,storyTracker)&&flycamReady()&&flycamApis.stack.available())
            if(const uint64_t player=flycamApis.stack.player(anchor.entity))if(const auto st=flycamApis.stack.stack(player);st&&!st->empty())
                if(const auto eye=flycamApis.stack.read(st->back());eye.available){
                    mod::overlay::Camera c;c.at=eye.position;for(size_t i=0;i<9;++i)c.rotation[i]=eye.rotation[i];
                    float fov=0;if(sampler->read(st->back()+mod::flycam::CameraFov,&fov,4)&&fov>10&&fov<150)c.fov=fov;
                    constexpr double Wide=16.0/9;   // the picture's shape: only the part of it matters
                    named.erase(std::remove_if(named.begin(),named.end(),[&](const auto& n){
                        const auto at=n.body?labelPoint(n.body):n.at;if(!at)return false;
                        const auto s=mod::overlay::project(c,*at,Wide,1);return mod::nametag::overList(s[0]/Wide,s[1],s[2]);}),named.end());}
#endif
        nameTags->limit(tagLimit);
        nameTags->tick(!(inEvent&&!photoGuard.paused()),named,anchor.pose.available&&anchor.pose.coherent?&anchor.pose.position:nullptr,mod::nowMs());
    }
    void Runtime::tickCarry(uint64_t now) {
        // What this porter carries, for the other players (others_carry); each session has senders of its own.
        const bool forOthers=config.othersCarry&&others;
        // The player's own cargo is also read for the cases on the self body's backpack (charGearSelfLoad).
        if((!forOthers&&!charGearSelfOn(*this))||!sampler||now-carryReadAt<250)return;
#ifndef MOD_FAKE_NETWORK
        if(!cargoManagerSlot)return;
#endif
        carryReadAt=now;uint64_t manager=0;std::optional<mod::carry::Summary> read;
        auto anchor=anchorNow();
        mod::carry::Why why;why.kind=mod::carry::Fail::NoManager;why.at="manager slot";
        if(anchor.entity&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
            if(auto items=mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager,&why))read=mod::carry::summarise(*items);
#ifdef MOD_FAKE_NETWORK
        if(anchor.entity&&fakeCarried)read=*fakeCarried;   // the fake porter's load (mod_test_set_carry)
#endif
        // Not readable is a state of the game, not an event: the reading is kept and tried again every tick (carryOutage).
        if(anchor.entity||carryOutage.down()){
            const auto line=carryOutage.observe(bool(read)||!anchor.entity,why,inEvent?"a game event is running":"",now,sampler->base);
            if(!line.empty())note(("CARRY "+line+"\n").c_str());
        }
        std::string d=read?"porter carries "+mod::carry::describe(*read):"";
        if(!d.empty()&&d!=carryLast){carryLast=d;note(("CARRY "+d+"\n").c_str());}
        // Where the cases sit, measured from this porter's backpack (found by the gear read), twice a second.
        std::optional<std::vector<mod::carryplace::Placed>> placedNow;   // only on the passes that measured
        if(now-placeReadAt>=500&&anchor.entity&&manager&&ownBackpack){
            placeReadAt=now;auto pack=mod::puppet::readEntityPose(*sampler,ownBackpack);
            if(pack.available&&pack.coherent){
                auto placed=mod::carryplace::readPlaced(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager,mod::puppet::transform(pack));
                placedNow=placed;
            }
        }
        charGearOwnCarry(*this,read,placedNow);
        if(forOthers)if(auto sent=others->carries(read,placedNow,now))note(("CARRY "+std::to_string(sent)+" events of what this porter carries -> other players\n").c_str());
    }
    uint64_t Runtime::repQueue(uint64_t entity,uint64_t* repOut){
        uint64_t rep=0,head=0;if(!entity||!sampler||!sampler->read(entity+0x60,&rep,8)||!rep||!sampler->read(rep+0x228,&head,8))return 0;
        if(repOut)*repOut=rep;
        return head;
    }
    void Runtime::cullQuiet(uint64_t now){
        uint64_t manager=0,vtable=0;
        if(!sampler||!sampler->read(sampler->base+0x578c130,&manager,8)||!manager||!sampler->read(manager,&vtable,8)||vtable!=sampler->base+0x3c0e780)return;
        auto busy=[&]{uint8_t pass=0;uint32_t jobs=0;return sampler->readOnce(manager+0x3c,&pass,1)&&sampler->readOnce(manager+8,&jobs,4)&&(pass||jobs);};
        ++cullTicks;
        if(busy()){++cullBusy;auto t0=mod::nowUs();while(busy()){if(mod::nowUs()-t0>4000){++cullGaveUp;break;}std::this_thread::yield();}}
        if(now-cullNotedAt>=60000&&cullBusy){cullNotedAt=now;std::ostringstream o;o<<"CULL a pass was running when the tick began "<<cullBusy<<" of "<<cullTicks<<" times; not over within 4 ms "<<cullGaveUp<<" times\n";note(o.str().c_str());}
    }
    void Runtime::repTickStart(){
        if(!sampler)return;
        // This porter (and a body the mod watches, none now): the mod calls the game on them from its tick.
        repBody.entity=repWatch;repSelf.entity=anchorNow().entity;
        for(auto* w:{&repBody,&repSelf}){w->entryEntity=w->entity;w->entryHead=repQueue(w->entity);if(w->entryHead)++w->waiting;}
    }
    void Runtime::quietInventoryOf(uint64_t body,uint64_t now,uint64_t& kukanBody,uint64_t& kukanComponent){
        if(!sampler||!body){kukanBody=0;kukanComponent=0;return;}
        uint64_t vtable=0;
        if(body!=kukanBody||!kukanComponent||!sampler->read(kukanComponent,&vtable,8)||vtable!=sampler->base+0x3d7eec8){
            kukanBody=body;kukanComponent=0;int32_t count=0;uint64_t list=0;
            if(!sampler->read(body+mod::game::Entity::ComponentCount,&count,4)||!sampler->read(body+mod::game::Entity::Components,&list,8)||!list||count<=0||count>512)return;
            std::vector<uint64_t> parts;parts.resize(size_t(count));if(!sampler->read(list,parts.data(),parts.size()*8))return;
            for(auto part:parts){uint64_t v=0;if(part&&sampler->read(part,&v,8)&&v==sampler->base+0x3d7eec8){kukanComponent=part;break;}}
            if(!kukanComponent)return;
        }
        uint8_t state=0;if(!sampler->read(kukanComponent+0x270,&state,1)||!(state&1))return;
#ifdef _WIN32
        *reinterpret_cast<volatile uint8_t*>(kukanComponent+0x270)=uint8_t(state&~1u);
#endif
        ++kukanCleared;
        if(kukanCleared!=kukanNoted&&(kukanNoted<3||now-kukanNotedAt>=30000)){kukanNoted=kukanCleared;kukanNotedAt=now;
            note(("BODY the body's inventory component had been switched on by the game: switched off ("+std::to_string(kukanCleared)+" times so far)\n").c_str());}
    }
    void Runtime::tickCrowd(const mod::puppet::Anchor& anchor,uint64_t now){
        if(!crowdBodies||(!crowdWanted&&!crowdBodies->size()))return;
        uint64_t began=mod::nowUs();
        if(othersState->crowdTickAt&&now-othersState->crowdTickAt>othersState->crowdGapWorstMs)othersState->crowdGapWorstMs=now-othersState->crowdTickAt;
        othersState->crowdTickAt=now;
        // Rings of 6, 12, 18 ... bodies, 2 m apart around this porter, at his height (flat ground is assumed). With no
        // readable porter they wait hidden.
        std::vector<mod::puppet::Transform> places(crowdWanted);std::vector<mod::others::Want> wants(crowdWanted);
        bool centred=anchor.entity&&anchor.pose.available;
        mod::puppet::Transform centre;if(centred)centre=mod::puppet::transform(anchor.pose);
        for(size_t i=0;i<crowdWanted;++i){
            size_t ring=1,first=0;while(i>=first+6*ring){first+=6*ring;++ring;}
            double angle=6.283185307179586*double(i-first)/double(6*ring),radius=2.0*double(ring);
            places[i]=centre;places[i].position[0]+=radius*std::cos(angle);places[i].position[1]+=radius*std::sin(angle);
            wants[i].key=i;if(centred)wants[i].goal=&places[i];
        }
        crowdBodies->drive(wants,anchor,now);
        uint64_t took=mod::nowUs()-began;othersState->crowdSumUs+=took;++othersState->crowdTicks;if(took>othersState->crowdWorstUs)othersState->crowdWorstUs=took;
        if(now-othersState->crowdNotedAt>=5000){othersState->crowdNotedAt=now;std::ostringstream o;
            o<<"CROWD wanted "<<crowdWanted<<" made "<<crowdBodies->made()<<" driving "<<crowdBodies->driving()<<" given up "<<crowdBodies->givenUp()<<" tick avg "<<(othersState->crowdTicks?othersState->crowdSumUs/othersState->crowdTicks:0)<<" us worst "<<othersState->crowdWorstUs
             <<" us, longest gap between ticks "<<othersState->crowdGapWorstMs<<" ms over "<<othersState->crowdTicks<<" ticks\n";note(o.str().c_str());
            othersState->crowdSumUs=othersState->crowdTicks=othersState->crowdWorstUs=othersState->crowdGapWorstMs=0;}
    }
    void Runtime::watchRing(uint64_t clockUs){
#ifdef _WIN32
        uint64_t last=gameTickUs.load(std::memory_order_relaxed);
        if(!last||clockUs<last||clockUs-last<2000000||clockUs-ringTriedUs<500000)return;
        ringTriedUs=clockUs;mod::guard::breakEndlessWalk();
        unsigned n=mod::guard::ringsBroken.load();
        if(n!=ringNoted){ringNoted=n;try{note(("GUARD the game thread was waiting for a walk of a dangling queue that did not end: the walk was sent to its end ("+std::to_string(n)+" so far)\n").c_str());}catch(...){}}
#else
        (void)clockUs;
#endif
    }
    void Runtime::repTickEnd(uint64_t now){
        gameTickUs.store(mod::nowUs(),std::memory_order_relaxed);
        if(!repTried&&sampler){repTried=true;
#ifdef _WIN32
            if(mod::labpins::repFlushDiffers(*sampler).empty()){auto f=reinterpret_cast<void(*)(uint64_t)>(sampler->base+mod::labpins::RepFlush);repFlush=[f](uint64_t rep){f(rep);};}
#endif
        }
        // Only what was queued during this tick (the queue was empty when the tick began, or the entity is new to
        // this tick): those nodes are fresh.
        repBody.entity=repWatch;
        for(auto* w:{&repBody,&repSelf}){
            uint64_t rep=0;
            if(repFlush&&w->entity&&(w->entity!=w->entryEntity||!w->entryHead)&&repQueue(w->entity,&rep)&&rep){repFlush(rep);++w->flushed;}
        }
        uint64_t sum=repBody.flushed+repBody.waiting+repSelf.flushed+repSelf.waiting;
        if(sum!=repNoted&&now-repNotedAt>=30000){repNoted=sum;repNotedAt=now;
            std::ostringstream o;o<<"REP deferred calls queued in the mod's tick were run at its end: body "<<repBody.flushed<<", porter "<<repSelf.flushed<<" times; found waiting when a tick began: body "<<repBody.waiting<<", porter "<<repSelf.waiting<<" times\n";note(o.str().c_str());}
    }
    void Runtime::tickGuard() {
#ifdef _WIN32
        unsigned n=mod::guard::skipped.load();
        if(n!=guardNoted){
            for(unsigned i=guardNoted;i<n&&i<8;++i){
                auto& e=mod::guard::seen[i];mod::ImageBase base=sampler?sampler->base:mod::ImageBase{};std::ostringstream o;o<<std::hex<<"GUARD hit "<<i<<": target 0x"<<e.target<<" vtable ";
                if(base&&e.vtable>=base&&e.vtable<base.address()+0x8000000)o<<"ds.exe+0x"<<e.vtable-base;else o<<"0x"<<e.vtable;
                o<<" callers ds.exe+0x"<<(e.caller>=base?e.caller-base:0)<<" ds.exe+0x"<<(e.caller2>=base?e.caller2-base:0)<<"\n";note(o.str().c_str());
            }
            guardNoted=n;note(("GUARD a deferred call with a bad function was skipped ("+std::to_string(n)+" so far; "+std::to_string(mod::guard::abandoned.load())+" times the rest of that entity's queue was dropped)\n").c_str());}
        unsigned w=mod::guard::walkLeft.load()+mod::guard::abandoned.load();
        if(w!=walkNoted){walkNoted=w;std::ostringstream o;o<<"GUARD a dangling queue of deferred calls was left "<<w<<" times ("<<mod::guard::unwound.load()<<" from deeper frames); entities"<<std::hex;
            for(auto& q:mod::guard::queueEntity)if(uint64_t e=q.load())o<<" 0x"<<e;
            o<<"\n";note(o.str().c_str());}
        unsigned c=mod::guard::cullSkipped.load();
        if(c!=cullNoted&&(c<16||c-cullNoted>=1000||!cullNoted)){
            cullNoted=c;std::ostringstream o;o<<"GUARD the culling job met a drawable that had left the tree: skipped ("<<c<<" so far, "<<mod::guard::cullRepaired.load()<<" mended)";
            mod::ImageBase base=sampler?sampler->base:mod::ImageBase{};
            for(auto& s:mod::guard::cullSeen)if(uint64_t at=s.object.load())o<<std::hex<<"; object 0x"<<at<<" vtable ds.exe+0x"<<(s.vtable>=base?s.vtable-base:0)<<" index 0x"<<s.index<<" flags 0x"<<s.flags<<std::dec<<" x"<<s.hits.load();
            o<<"\n";note(o.str().c_str());}
#endif
    }
    std::string Runtime::storyState(const mod::story::SaveState& s){
        std::ostringstream o;o<<"readable="<<s.readable<<" in_game="<<s.inGame<<" requests="<<s.requests<<" pending_type="<<int(s.pendingType)<<" module_state="<<int(s.module);
        if(storyNewest)o<<" newest="<<storyNewest->folder<<" size="<<storyNewest->size<<" time="<<storyNewest->time;else o<<" newest=none";
        return o.str();
    }
    void Runtime::tickHostFinish(uint64_t now){
        if(!sampler||now<finishAt+500)return;
        finishAt=now;
        // One mod-log line per reason, so a feature that stays idle says why without repeating itself.
        auto once=[&](const std::string& key,const std::string& text){if(finishLogged.insert(key).second)note(("STORYFINISH "+text+"\n").c_str());};
        auto put=[&](const std::filesystem::path& file,const std::string& text)->bool{
            std::string why;return common::replaceFile(file,text,why);};
        auto slurp=[&](const std::filesystem::path& file){std::ifstream f(file,std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});};
        // The launcher may finish its checks (is this player the server's publisher?) after the game started: until this player
        // is the publisher the session file is read again.
        if(!finishSession||(!finishHost&&now>=finishSessionAt+2000)){
            finishSessionAt=now;
            try{
                auto session=mod::storyfinish::session(json::parseFile(slurp(storyFolder/"story-finish-session.json"),4096));
                if(!finishSession||session.instance!=finishSession->instance||session.publisher!=finishSession->publisher||session.shared!=finishSession->shared)finishSession=session;
                if(!finishSession->why.empty())once("why:"+finishSession->why,"idle: "+finishSession->why);
                if(finishSession->shared&&finishSession->publisher&&!finishHost){
                    std::vector<uint64_t> restored;
                    try{restored=mod::storyfinish::pendingFrom(*finishSession,json::parseFile(slurp(storyFolder/"story-finish-pending.json"),2048));}catch(const std::exception&){}
                    finishHost=std::make_unique<mod::storyfinish::Host>(*finishSession,restored);
                }
            }catch(const std::exception&){if(!finishSession)return;}
        }
        if(!finishSession)return;
        if(!finishHost){
            if(finishSession->shared)try{
                auto v=json::parseFile(slurp(storyFolder/"story-finish-offer.json"),4096);
                if(!finishAnnounced){try{finishAnnounced=mod::storyfinish::announcedFrom(*finishSession,json::parseFile(slurp(storyFolder/"story-finish-announced.json"),512));}catch(const std::exception&){finishAnnounced=0;}}
                if(mod::storyfinish::offered(*finishSession,v,std::max(finishOfferSeen,*finishAnnounced))){
                    auto c=world::storyfinish::coverage(v);finishOfferSeen=v.get("generation").integer();auto host=world::storysave::title(v.get("host").string());
                    auto text=v.get("other_story").boolean()?std::string("The host now plays another story playthrough. Their save is offered at your next start. Your own save is kept."):
                        (host.empty()?std::string("The host"):host)+(c.orders.size()==1?" finished a story order.":" finished "+std::to_string(c.orders.size())+" story orders.")+" Their save is offered at your next start. Your own save is kept, and you can finish it yourself.";
                    storyLines.emplace_back(mod::debugmenu::wide(text));
                    finishAnnounced=finishOfferSeen;put(storyFolder/"story-finish-announced.json",mod::storyfinish::announcedDocument(*finishSession,finishOfferSeen).dump());
                }
            }catch(const std::exception&){}
            return;
        }
        const auto settings=storyPolicy.settings(config.shareStoryCases,config.groupOrders,now,config.storyFinish);
        mod::storyfinish::View v;v.now=now;auto going=worldGoing();auto anchor=anchorNow();
        v.loaded=cache.available&&anchor.entity&&!going.second;
        const auto state=mod::story::readSaveState(*sampler,sampler->base);
        v.active=settings.finish=="host"&&settings.hostFinish&&settings.storySave&&crowd&&crowd->client().online();
        v.saveBusy=!state.readable||state.requests||state.pending;
        const auto u=mod::ui::read(*sampler,sampler->base,v.loaded);
        v.quiet=mod::storyfinish::quiet(state.inGame,cache.gated,inEvent,going.first||going.second,anchor.entity,u);
        v.room=mod::storyfinish::room(state.inGame,cache.gated,inEvent,going.first||going.second,anchor.entity,u);
        if(v.loaded)v.orders=orderSnap.orders(*sampler,sampler->base,now);
        // A missing or ambiguous account folder only stops the capture of a file: completions are still noted.
        if(!finishAccount)try{finishAccount=mod::story::account(storyFolder,mod::story::storeOf(sampler->base));}catch(const std::exception& e){once(std::string("account:")+e.what(),std::string("cannot find the save folder, completions are kept but nothing is captured: ")+e.what());}
        v.account=bool(finishAccount);
        if(finishAccount)v.newest=mod::story::newest(finishAccount->folder);
        auto step=finishHost->tick(v);const auto file=storyFolder/"story-finish-ready.json";
        if(step.pending&&!put(storyFolder/"story-finish-pending.json",mod::storyfinish::pendingDocument(*finishSession,*step.pending).dump()))once("pending","could not write the pending completions");
        if(step.clear){std::error_code ec;std::filesystem::remove(file,ec);finishAwait.reset();
            auto reset=mod::storyfinish::document(*finishSession);reset.set("reset",true);reset.set("timeline_reset",now);
            if(!put(storyFolder/"story-finish-reset.json",reset.dump()))once("reset","could not write the reset request");}
        if(step.save)try{if(!finishSave)finishSave=mod::story::nativeSave(*sampler);finishSave();}
            catch(const std::exception& e){finishHost->failed();note((std::string("STORYFINISH save unavailable: ")+e.what()+"\n").c_str());}
        if(step.ready)try{
            auto m=*step.ready;std::string why;auto c=launcher::saves::named(finishAccount->folder,m.file.folder,&why);
            auto after=mod::story::newest(finishAccount->folder);
            if(!c||!after||!(*after==m.file)||c->bytes.size()!=m.file.size)return;
            m.hash=world::storysave::hash(c->bytes);m.time=int64_t(std::time(nullptr));
            auto manifest=mod::storyfinish::document(m);manifest.set("host",world::storysave::title(finishSession->name));
            if(!put(file,manifest.dump()))return;
            finishHost->published();finishAwait=m;
            // Saved here is not yet sent: the launcher says so by writing the published file (below).
            storyLines.emplace_back(u"Saved; sending to your group.");
        }catch(const std::exception& e){note((std::string("STORYFINISH waiting for the finished save: ")+e.what()+"\n").c_str());}
        if(finishAwait)try{
            if(mod::storyfinish::publishedMatches(json::parseFile(slurp(storyFolder/"story-finish-published.json"),512),finishAwait->covered,finishAwait->hash)){
                storyLines.emplace_back(u"Your group can continue from your save.");finishAwait.reset();}
        }catch(const std::exception&){}
    }
    // ---- The player's own things (docs/design/group-story-save.md, "Keeping your own things") ----
    void Runtime::ownRead(){
        if(own)return;
        own.emplace();std::ifstream f(storyFolder/world::groupstory::OwnFile,std::ios::binary);if(!f)return;
        const std::string text((std::istreambuf_iterator<char>(f)),{});
        try{*own=world::groupstory::own(json::parseFile(text,world::groupstory::GearBytes));}
        catch(const std::exception& e){*own={};note((std::string("OWNTHINGS the launcher's file is not readable, nothing is settled at this start: ")+e.what()+"\n").c_str());}
    }
    void Runtime::ownStart(){
        ownRead();if(!own->any()||!caseCore)return;
        mod::caseledger::OwnThings t;t.undo=own->undo;t.batch=own->batch;t.choice=own->choice;t.apart=own->apart;t.items=mod::caseledger::itemsFrom(own->items);
        if(t.items.size()!=own->items.items().size())note(("OWNTHINGS "+std::to_string(own->items.items().size()-t.items.size())+" things in the record cannot be read and are left out\n").c_str());
        // Fresh: this game starts from the save as it was put in place, so nothing in it is his own yet.
        if(!own->batch.empty())try{
            const auto account=mod::story::account(storyFolder,mod::story::storeOf(sampler->base));ownSave=mod::story::newest(account.folder);
            const auto c=ownSave?launcher::saves::named(account.folder,ownSave->folder):std::nullopt;t.fresh=c&&world::storysave::hash(c->bytes)==own->taken;
        }catch(const std::exception& e){note((std::string("OWNTHINGS the save cannot be looked at: ")+e.what()+"\n").c_str());}
        note(("OWNTHINGS to settle: "+std::to_string(t.undo.size())+" undone, "+(t.batch.empty()?std::string("no take"):"a take with "+std::to_string(t.items.size())+" things ("+t.choice+(t.fresh?", not played on yet":", played on since")+")")+"\n").c_str());
        caseCore->own(std::move(t));
    }
    void Runtime::casesRead(){
        if(saveCases)return;
        saveCases.emplace();std::ifstream f(storyFolder/world::groupstory::CasesFile,std::ios::binary);if(!f)return;
        const std::string text((std::istreambuf_iterator<char>(f)),{});
        try{*saveCases=world::groupstory::casesList(json::parseFile(text,world::groupstory::GearBytes));}
        catch(const std::exception& e){saveCases->clear();note((std::string("CASES the record of the saves' shared cargo was damaged and starts again: ")+e.what()+"\n").c_str());}
    }
    // What each save he may start from holds: all that are noted, for he may pick an older one in the game's own list (Core::pickSaved).
    std::vector<std::vector<mod::caseledger::Saved>> Runtime::savedLists(){
        casesRead();std::vector<std::vector<mod::caseledger::Saved>> out;
        for(auto g=saveCases->rbegin();g!=saveCases->rend();++g)out.push_back(mod::caseledger::savedFrom(g->items));
        return out;}
    void Runtime::savedStart(){
        if(!caseCore)return;
        try{
            auto lists=savedLists();const auto account=mod::story::account(storyFolder,mod::story::storeOf(sampler->base));const auto save=mod::story::newest(account.folder);
            const auto bytes=save?launcher::saves::named(account.folder,save->folder):std::nullopt;
            if(bytes&&!world::groupstory::find(*saveCases,world::storysave::hash(bytes->bytes))){
                // The game ended before the mod could look at the file it had just written: what was noted as that save began, by the times of the two files.
                std::error_code a,b;const auto now=storyFolder/world::groupstory::CasesNowFile;
                const auto began=std::filesystem::last_write_time(now,a),wrote=std::filesystem::last_write_time(account.folder/save->folder/"checkpoint.dat",b);
                if(a||b||!world::groupstory::noteOf(began,wrote))note(("CASES nothing was noted of the shared cargo in "+save->folder+"\n").c_str());
                else{
                    std::ifstream f(now,std::ios::binary);const std::string text((std::istreambuf_iterator<char>(f)),{});
                    lists.insert(lists.begin(),mod::caseledger::savedFrom(world::groupstory::gearNow(json::parseFile(text,world::groupstory::GearBytes)).items));
                    note(("CASES "+save->folder+" holds "+std::to_string(lists.front().size())+" shared cases (noted as it began)\n").c_str());}}
            note(("CASES the shared cargo of "+std::to_string(lists.size())+" saves is noted\n").c_str());caseCore->saves(std::move(lists));
        }catch(const std::exception& e){note((std::string("CASES what the saves hold cannot be read: ")+e.what()+"\n").c_str());}
    }
    void Runtime::ownSettled(){
        if(!caseCore||!own||!own->any())return;
        const std::string state=caseCore->ownState();if(state.empty()||state==ownTold)return;
        ownTold=state;world::groupstory::OwnDone done;done.undo=own->undo;if(state!="full")done.batch=own->batch;
        std::string why;if(!common::replaceFile(storyFolder/world::groupstory::OwnDoneFile,world::groupstory::document(done).dump(),why))note(("OWNTHINGS the launcher could not be told: "+why+"\n").c_str());
        note(("OWNTHINGS settled: "+state+"\n").c_str());
        if(state=="full")storyLines.emplace_back(u"The server has no room to give you your own gear back now. It is asked again at your next start.");
    }
    // Whether the things he has now can be told from everybody else's: with a server once it has said which are shared, else always.
    bool Runtime::gearKnown(bool loaded,uint64_t now){
        if(!loaded)return gearWaitSince=0,false;
        if(!config.caseLedger||config.onlineServer.empty()||config.strandToken.empty())return cargoManagerSlot!=0;
        if(caseCore&&!caseCore->helloPending()&&!caseCore->question().active)return gearWaitSince=0,true;
        // No answer for a minute: he plays without the server. What he has is noted as it is, with the shared cases among it (Gear::apart).
        if(!gearWaitSince)gearWaitSince=now;
        return now>=gearWaitSince+60000&&!(caseCore&&caseCore->question().active)&&cargoManagerSlot;
    }
    world::groupstory::Gear Runtime::gearLook(){
        world::groupstory::Gear g;g.of=own?own->of:std::string();g.apart=caseCore&&!caseCore->helloPending();
        if(g.apart){g.items=mod::caseledger::itemsDocument(caseCore->things());g.cases=mod::caseledger::savedDocument(caseCore->holds());return g;}
        uint64_t manager=0;if(!sampler->read(cargoManagerSlot,&manager,8)||!manager)return g;
        auto records=cargoSnap.take(*sampler,manager,cargoManagerVtable,mod::nowMs(),mod::activeTimers().cargoFullScanMs);
        records.erase(std::remove_if(records.begin(),records.end(),[this](const mod::cargo::Record& x){return (!jobGearSet.idle()&&jobGearSet.has(x.index,x.hash,x.position))||(!jobCargoSet.idle()&&jobCargoSet.has(x.index,x.hash,x.position));}),records.end());
        mod::worldpost::annotate(*sampler,records);
        std::string why;mod::worldgen::annotate(records,mod::worldgen::read(*sampler,&why));   // what the world made is not his
        g.items=mod::caseledger::itemsDocument(mod::caseledger::thingsOf(records));return g;
    }
    void Runtime::tickGroupBook(uint64_t now){
        if(!sampler||now<bookAt+500)return;
        bookAt=now;
        auto once=[&](const std::string& key,const std::string& text){if(bookLogged.insert(key).second)note(("GROUPSTORY "+text+"\n").c_str());};
        auto slurp=[&](const char* name){std::ifstream f(storyFolder/name,std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});};
        if(!finishAccount)try{finishAccount=mod::story::account(storyFolder,mod::story::storeOf(sampler->base));}
            catch(const std::exception& e){once(std::string("account:")+e.what(),std::string("cannot find the save folder, so this story is not compared with the group's: ")+e.what());return;}
        if(!finishAccount)return;
        // The launcher says whether this player's story is offered to the group; it may change its mind while the game runs.
        if(!bookSessionAt||now>=bookSessionAt+5000){
            bookSessionAt=now;
            try{auto s=json::parseFile(slurp("story-group-session.json"),4096);bookOffer=s.get("format").integer()==1&&s.get("offer").boolean();}catch(const std::exception&){bookOffer=false;}
            // Somebody finished orders elsewhere, or this player's own save arrived: said once for each piece of news, when the picture is the world's.
            if(cache.available&&!inEvent)if(const auto text=slurp("story-group-news.json");!text.empty()&&text!=bookNews){bookNews=text;
                try{const auto said=mod::groupbook::newsLine(json::parseFile(text,4096));if(!said.empty())storyLines.emplace_back(mod::debugmenu::wide(said));}catch(const std::exception&){}}}
        mod::groupbook::View v;v.now=now;auto going=worldGoing();auto anchor=anchorNow();
        v.loaded=cache.available&&anchor.entity&&!going.second;
        const auto state=mod::story::readSaveState(*sampler,sampler->base);
        v.saveBusy=!state.readable||state.requests||state.pending;
        if(!state.readable)once("state","the game's save state cannot be read, so no save is compared with the group's");
        const auto u=mod::ui::read(*sampler,sampler->base,v.loaded);
        v.quiet=mod::storyfinish::quiet(state.inGame,cache.gated,inEvent,going.first||going.second,anchor.entity,u);
        v.capture=bookOffer;
        if(v.loaded)v.orders=orderSnap.orders(*sampler,sampler->base,now);
        v.newest=mod::story::newest(finishAccount->folder);
        const auto step=bookRecorder.tick(v);
        // One look at a save's bytes for both notes.
        std::string hashed;const auto hashOf=[&](const mod::story::Stamp& s)->const std::string&{
            if(!hashed.empty())return hashed;
            auto c=launcher::saves::named(finishAccount->folder,s.folder);auto after=mod::story::newest(finishAccount->folder);
            if(c&&after&&*after==s&&c->bytes.size()==s.size)hashed=world::storysave::hash(c->bytes);   // else written again meanwhile: the next look sees that one
            return hashed;};
        ownRead();
        if(caseCore&&ownSave&&v.newest&&!(*v.newest==*ownSave)){ownSave.reset();caseCore->ownPlayedOn();}   // he has a save of his own now
        try{
            mod::groupbook::GearKeeper::In g;g.now=now;g.known=gearKnown(v.loaded,now);g.saveBusy=v.saveBusy;g.newest=v.newest;
            const auto kept=gearKeeper.tick(g,[&]{return gearLook();});std::string why;
            // Written before the save is there: a game that is closed at once still leaves the record (the launcher compares the files' times).
            if(kept.begun&&!common::replaceFile(storyFolder/world::groupstory::GearNowFile,world::groupstory::gearNow(gearKeeper.held()).dump(),why))once("gearnow","the things in this save could not be noted: "+why);
            if(kept.begun&&!common::replaceFile(storyFolder/world::groupstory::CasesNowFile,world::groupstory::gearNow(world::groupstory::casesOf(gearKeeper.held())).dump(),why))once("casesnow","the shared cargo in this save could not be noted: "+why);
            if(kept.settled&&!hashOf(*kept.settled).empty()){
                if(!saveGear){saveGear.emplace();const auto text=slurp(world::groupstory::GearFile);
                    if(!text.empty())try{*saveGear=world::groupstory::gears(json::parseFile(text,world::groupstory::GearBytes));}catch(const std::exception& e){saveGear->clear();once("gears",std::string("the record of the saves' things was damaged and starts again: ")+e.what());}}
                auto entry=gearKeeper.held();entry.hash=hashed;
                casesRead();{auto c=world::groupstory::casesOf(entry);c.file=kept.settled->folder;world::groupstory::noteCases(*saveCases,std::move(c));}
                if(!common::replaceFile(storyFolder/world::groupstory::CasesFile,world::groupstory::document(*saveCases).dump(),why))once("caseswrite","the record of the saves' shared cargo could not be written: "+why);
                if(caseCore&&entry.apart)caseCore->saves(savedLists());   // what a load from now on may bring back
                const auto count=entry.items.items().size();const bool apart=entry.apart;world::groupstory::note(*saveGear,std::move(entry));
                if(common::replaceFile(storyFolder/world::groupstory::GearFile,world::groupstory::document(*saveGear).dump(),why))note(("OWNTHINGS noted "+kept.settled->folder+": "+std::to_string(count)+" things"+(apart?"":" (without the server)")+"\n").c_str());
                else once("gearwrite","the record of the saves' things could not be written: "+why);}
        }catch(const std::exception& e){once(std::string("gear:")+e.what(),std::string("the things in a save could not be noted: ")+e.what());}
        if(step.save)try{if(!finishSave)finishSave=mod::story::nativeSave(*sampler);finishSave();note("GROUPSTORY an order is finished: asked the game for a save\n");}
            catch(const std::exception& e){once(std::string("save:")+e.what(),std::string("no save could be asked for: ")+e.what());}
        if(step.noted)try{
            if(hashOf(step.noted->file).empty())return;
            if(!book){book.emplace();const auto text=slurp("story-group-saves.json");
                if(!text.empty())try{*book=world::groupstory::book(json::parseFile(text,world::groupstory::BookBytes));}catch(const std::exception& e){book->clear();once("book",std::string("the list of the saves' orders was damaged and starts again: ")+e.what());}}
            world::groupstory::note(*book,hashed,step.noted->done);std::string why;
            if(common::replaceFile(storyFolder/"story-group-saves.json",world::groupstory::document(*book).dump(),why))note(("GROUPSTORY noted "+step.noted->file.folder+": "+std::to_string(step.noted->done.size())+" main orders finished\n").c_str());
            else once("write","the list of the saves' orders could not be written: "+why);
        }catch(const std::exception& e){once(std::string("note:")+e.what(),std::string("a save could not be noted: ")+e.what());}
    }
    void Runtime::tickStory(uint64_t now) {
        tickHostFinish(now);
        tickGroupBook(now);
        if(!sampler)return;
        // The lab commands below run while puppet_probe is on, as the other puppet command files do: only while a command
        // waits or a watch runs.
        if(!(config.puppetProbe&&(storyWatchUntil||commandWaiting(storyCommand))))return;
        if(!storyTried){
            storyTried=true;
            try{storyAccount=mod::story::account(storyFolder,mod::story::storeOf(sampler->base));}catch(const std::exception& e){note((std::string("STORY saves unavailable: ")+e.what()+"\n").c_str());}
            try{storySave=mod::story::nativeSave(*sampler);}catch(const std::exception& e){note((std::string("STORY save request unavailable: ")+e.what()+"\n").c_str());}
            try{storyLoad=mod::story::nativeLoad(*sampler);}catch(const std::exception& e){note((std::string("STORY load request unavailable: ")+e.what()+"\n").c_str());}
        }
        auto state=mod::story::readSaveState(*sampler,sampler->base);
        bool inWorld=cache.available&&!cache.gated&&!inEvent&&state.readable&&state.inGame;
        // Lab commands, each one call alone: "save 1", "load <type*100+slot>" (100: manualsave0), "state 0",
        // "watch <seconds>" (the save state twice a second).
        if(commandWaiting(storyCommand)){
            auto text=takeCommand(storyCommand,"story");
            auto stamp=mod::runStamp();
            if(mod::puppet::parseCargoCommand(text,stamp,"state")){if(storyAccount)storyNewest=mod::story::newest(storyAccount->folder);note(("STORY test: state "+storyState(state)+"\n").c_str());}
            else if(auto w=mod::puppet::parseCargoCommand(text,stamp,"watch");w&&*w<=600){storyWatchUntil=now+uint64_t(*w)*1000;storyWatchNext=0;}
            else if(mod::puppet::parseCargoCommand(text,stamp,"save")){
                if(!storySave||!inWorld)note((std::string("STORY test: save not asked (")+(storySave?"not in the world":"unavailable")+")\n").c_str());
                else{note(("STORY test: asking for a checkpoint; before: "+storyState(state)+"\n").c_str());storySave();
                     note(("STORY test: asked; after: "+storyState(mod::story::readSaveState(*sampler,sampler->base))+"\n").c_str());if(!storyWatchUntil)storyWatchUntil=now+90000;}
            }
            else if(auto l=mod::puppet::parseCargoCommand(text,stamp,"load");l&&*l<10000){
                if(!storyLoad||!inWorld||state.requests||state.pending)note((std::string("STORY test: load not asked (")+(!storyLoad?"unavailable":!inWorld?"not in the world":"the game is saving")+")\n").c_str());
                else{note(("STORY test: asking the game to load type "+std::to_string(*l/100)+" slot "+std::to_string(*l%100)+"; before: "+storyState(state)+"\n").c_str());
                     int r=storyLoad(uint8_t(*l/100),uint8_t(*l%100));
                     note(("STORY test: load result "+std::to_string(r)+" (0 not asked, 1 the game does not list that save, 2 asked); after: "+storyState(mod::story::readSaveState(*sampler,sampler->base))+"\n").c_str());if(!storyWatchUntil)storyWatchUntil=now+90000;}
            }
            else note("STORY test: command refused\n");
        }
        if(storyWatchUntil&&now>=storyWatchNext){
            storyWatchNext=now+500;if(now>=storyWatchUntil)storyWatchUntil=0;
            if(storyAccount)storyNewest=mod::story::newest(storyAccount->folder);
            note(("STORY watch: porter="+std::to_string(cache.available)+" event="+std::to_string(inEvent)+" "+storyState(state)+"\n").c_str());
        }
    }
    unsigned Runtime::deliverUnitHere(const mod::orders::Unit& u,uint32_t packed,float l0,float l1,bool removeCopies){
#ifdef _WIN32
        uint16_t seen=0;
        if(sampler->read(u.stateAt,&seen,2)&&seen==mod::orders::NotDelivered){
            std::memcpy(reinterpret_cast<void*>(u.stateAt+4),&packed,4);std::memcpy(reinterpret_cast<void*>(u.stateAt+0x10),&l0,4);std::memcpy(reinterpret_cast<void*>(u.stateAt+0x14),&l1,4);
            *reinterpret_cast<uint16_t*>(u.stateAt)=mod::orders::Delivered;
        }
#else
        (void)packed;(void)l0;(void)l1;
#endif
        unsigned removed=0;uint64_t manager=0;
        if(removeCopies&&cargoDelete&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
            for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords))
                if(r.mission==u.mission&&r.unit==u.unit&&mod::cargo::location(r)==mod::cargo::InWorld){cargoDelete(r.index);++removed;}
        return removed;
    }
    bool Runtime::fightVisiting() const {return fights&&(fights->role()==mod::fights::Role::Visitor||fights->shown());}
    void Runtime::tickFights(uint64_t now){
        if(auto* g=bossGlueGet()){g->finishTick(now);   // the owner's catchers' attacks, every tick (enemyattack.h)
            std::vector<uint64_t> fightMine;for(const auto& [k,e]:catcherPosesFights.mine)fightMine.push_back(e);
            const std::optional<std::array<double,3>> sam=cache.available&&!cache.gated?std::optional<std::array<double,3>>{{cache.local.position[0],cache.local.position[2],cache.local.position[1]}}:std::nullopt;   // the game's axes
            g->attackTick(now,fightMine,sam);}
        if(storyBoss&&storyBoss->role()!=mod::storyboss::Role::None)return;   // story boss owns the fight channel right now
#ifndef MOD_MUTANT_FIGHT_SETTINGS
        if(!crowd||!sampler||!(config.hostFights||config.joinFights))return;
#else
        if(!crowd||!sampler)return;
#endif
        if(!fights){
            mod::fights::Api api;
#ifdef MOD_FAKE_NETWORK
            api=fakeBts.api();
#else
            try{api.command=mod::bts::nativeCatcher(*sampler);api.hurt=mod::bts::nativeHurt(*sampler);api.destroy=mod::bts::nativeDestroy(*sampler);
                if(auto* g=bossGlueGet())api.finish=g->finishCatcher();
                // The copy at the owner's fight place (the relay's axes x, y up, z; the game's x, y flat, z up). Without the
                // pinned calls the copy is brought at this porter as before.
                try{auto bring=mod::bts::nativeBring(*sampler);
                    api.bring=[bring](const std::array<double,3>& p,std::string& why){
                        auto b=bring({p[0],p[2],p[1]});why=mod::bts::bringText(b);return b==mod::bts::Bring::Started;};}
                catch(const std::exception& e){note((std::string("FIGHT the copy is brought at this porter: ")+e.what()+"\n").c_str());}}
            catch(const std::exception& e){if(!fightsTold){fightsTold=true;note((std::string("FIGHT unavailable: ")+e.what()+"\n").c_str());health.refuse("host_fights","fights cannot be shared here (the game's fight calls differ)",mod::nowMs());}return;}
            // A shown copy sent back: the catcher command 1, and the cleared sphere it adds taken out again by the
            // keep-clear window of catcherat_end 101 (tickSpawners), so the visitor's world keeps no cleared area.
            // One catcher entity (fights.h): the shown copy's catchers are woken before the mod ends the copy.
            api.unfollow=[this](const char* why){if(auto* g=bossGlueGet())g->fightUnfollow(why);};
            api.sendBack=[this,command=api.command]{
                auto before=mod::spawners::clearedSpheres(*sampler,sampler->base);
                command(1);spawnMade.keep.arm(std::move(before),spawnLook(),mod::nowMs());
                note(("SPAWN the fight shown for a visit is sent back (catcher command 1); new cleared spheres are taken out for "+std::to_string(mod::spawners::KeepClearMs/1000)+" s\n").c_str());};
#endif
            mod::fights::Settings s;s.host=config.hostFights;s.join=config.joinFights;s.finish=config.groupBossFinish;s.copies=config.groupBossMirror;
            s.handoff=config.fightHandoff||config.groupBossMirror;   // one catcher: it runs in the game of the Sam it engages (fights.h)
#ifdef MOD_MUTANT_FIGHT_SETTINGS
            s.host=s.join=true;
#endif
            fights=std::make_unique<mod::fights::Fights>(s,std::move(api),[this](const std::string& row){note(row.c_str());});
            note((std::string("FIGHT ready:")+(s.host?" hosts fights":"")+(s.join?" joins fights":"")+"\n").c_str());}
        if(now<fightsReadAt+200){
#ifndef MOD_FAKE_NETWORK
            // The copies follow every tick (the owner's place led by its velocity), on the last look's catchers.
            if(!fightCatchersSeen.empty())if(auto* g=bossGlueGet())g->fightCopies(fightCatchersSeen,fights->follow(),now);
#endif
            return;}
        fightsReadAt=now;
        std::array<double,3> at{cache.local.position[0],cache.local.position[1],cache.local.position[2]};bool available=cache.available&&!cache.gated;
#ifdef MOD_FAKE_NETWORK
        auto l=fakeBts.local(at,available);l.area=gameArea;
#else
        mod::fights::Local l;l.fights=mod::bts::readFights(*sampler,sampler->base);l.at=at;l.area=gameArea;l.available=available;l.dead=vitalsSeen.dead;l.caught=vitalsSeen.caught;
        {auto u=mod::ui::read(*sampler,sampler->base,cache.available);l.boss=(u.flagsKnown&&(u.flags&(uint64_t(1)<<15)))||replayRunning;
         if(u.flagsKnown&&(u.flags&(uint64_t(1)<<17)))l.caught=true;}   // Annihilation: a catcher's grab (the vitals' caught stays 0 through it)   // BossBattle (ui.h), or a boss replay (fact 12)
        if(auto* g=bossGlueGet())l.attacking=g->fightAttacking(now);
        if(l.fights.active>0)l.catchers=mod::bts::readCatchers(*sampler,sampler->base);
        if(fights->role()!=mod::fights::Role::None)l.gazers=censusNow().gazers(*sampler);
        // One catcher entity: the owner's catchers' places go with its states (fights.h).
        if(fights->role()==mod::fights::Role::Owner&&config.groupBossMirror&&!l.catchers.empty())if(auto* g=bossGlueGet())l.places=g->fightPlaces(l.catchers);
#endif
#ifndef MOD_MUTANT_ARENA_TRAP_OFFERED
        if(arenaAnyFight())l.boss=true;   // a titan or whale trap's fight: never offered, never a visit (jobrunner.h)
#endif
        fights->tick(l,crowd->client(),now);
#ifndef MOD_FAKE_NETWORK
        // A visitor's shown copy: its catchers asleep at the owner's (nothing followed: what was put to sleep is woken).
        if(auto* g=bossGlueGet())g->fightCopies(l.catchers,fights->follow(),now);
        fightCatchersSeen=fights->follow()?l.catchers:std::vector<mod::bts::Catcher>{};
        // The catcher's skeleton: the owner says its catchers' poses (those placed at this look), a visitor's asleep copies show them.
        catcherPosesFights={};
        if(auto* g=bossGlueGet();g&&config.groupBossMirror){
            const uint64_t owner=fights->owner();
            if(fights->role()==mod::fights::Role::Owner&&!l.places.empty())for(const auto& k:g->fightPoseMine())catcherPosesFights.mine[mod::catchercopy::poseKey(owner,k.catcherKey)]=k.entity;
            else if(fights->role()==mod::fights::Role::Visitor&&fights->follow())for(const auto& k:g->fightPoseCopies()){
                const uint64_t key=mod::catchercopy::poseKey(owner,k.catcherKey);catcherPosesFights.puppets[key]=k.entity;catcherPosesFights.authority[key]=owner;catcherPosesFights.actors[key]=k.actor;}}
#endif
    }
    mod::bossmirror::Glue* Runtime::bossGlueGet(){
#ifdef MOD_FAKE_NETWORK
        return nullptr;
#else
        if(!bossGlue&&!bossGlueTried&&sampler&&(config.groupBossMirror||config.groupBossHits||config.groupBossFinish||config.groupBossScale)){
            bossGlueTried=true;
            mod::bossmirror::GlueSettings g;g.mirror=config.groupBossMirror;g.hits=config.groupBossHits;g.finish=config.groupBossFinish;g.scale=config.groupBossScale;g.lethal=config.groupBossHitsLethal;
            bossGlue=std::make_unique<mod::bossmirror::Glue>(*sampler,g,[this](const std::string& row){note(row.c_str());});
        }
        return bossGlue.get();
#endif
    }
    void Runtime::tickStoryBoss(uint64_t now){
        if(auto* g=bossGlueGet())g->finishTick(now);
        if(fights&&fights->role()!=mod::fights::Role::None)return;   // ordinary catcher fight owns the fight channel right now
#ifndef MOD_MUTANT_STORYBOSS_SETTINGS
        if(!crowd||!sampler||!config.groupBosses)return;
#else
        if(!crowd||!sampler)return;
#endif
        if(!storyBoss){
            mod::storyboss::Api api;
#ifdef MOD_FAKE_NETWORK
            api=fakeBoss.api([]{return mod::nowMs();});
#else
            try{
                api.hurt=mod::storyboss::nativeHurt(*sampler);
                if(auto* g=bossGlueGet()){api.applyHit=g->applyHit();api.finish=g->finishPart();
                    api.titanHit=[this,g](const mod::storyboss::Part& p,float loss){
                        return cache.available&&!cache.gated&&g->titanStrike(p,anchorNow().entity,loss,true);
                    };}
            }catch(const std::exception& e){if(!storyBossTold){storyBossTold=true;note((std::string("STORYBOSS unavailable: ")+e.what()+"\n").c_str());health.refuse("group_bosses","story bosses cannot be fought together here (the game's boss calls differ); each of you fights alone",mod::nowMs());}return;}
#endif
            mod::storyboss::Settings settings;settings.replays=config.groupBossReplays;
            settings.higgs=config.groupBossHiggs;settings.cliff=config.groupBossCliff;
            settings.mirror=config.groupBossMirror;settings.hits=config.groupBossHits;settings.finish=config.groupBossFinish;settings.scale=config.groupBossScale;settings.lethal=config.groupBossHitsLethal;
            storyBoss=std::make_unique<mod::storyboss::StoryBoss>(settings,std::move(api),[this](const std::string& row){note(row.c_str());});
            note(settings.replays?"STORYBOSS ready (group_bosses on; kinds 110..114; Boss Battle replays shared as story bosses)\n":"STORYBOSS ready (group_bosses on; kinds 110..114)\n");
        }
        if(now<storyBossReadAt+100)return;
        storyBossReadAt=now;
        std::array<double,3> at{cache.local.position[0],cache.local.position[1],cache.local.position[2]};
        bool available=cache.available&&!cache.gated;
#ifdef MOD_FAKE_NETWORK
        auto l=fakeBoss.local(at,available);l.area=gameArea;
#else
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        bool isRep=replayRunning||(replayFact()==1);
        mod::storyboss::Settings humans;humans.higgs=config.groupBossHiggs;humans.cliff=config.groupBossCliff;
        humans.higgsUnitRva=config.groupBossHiggsUnitRva;humans.cliffUnitRva=config.groupBossCliffUnitRva;
        auto l=mod::storyboss::readLocal(*sampler,sampler->base,at,gameArea,available,vitalsSeen.dead,isRep,u.flags,u.flagsKnown,config.groupBossReplays,humans);
        l.caught=vitalsSeen.caught||(u.flagsKnown&&(u.flags&(uint64_t(1)<<17)));   // Annihilation: a catcher's grab
        if(auto* g=bossGlueGet())l.attacking=g->storyAttacking(now);
#endif
        const auto refusedBefore=storyBoss->counters().refusedUnknown;
#ifndef MOD_FAKE_NETWORK
        if(auto* g=bossGlueGet()){g->arenaTick(l,*storyBoss,now);g->tick(l,*storyBoss,now,cache.gated);}   // the owner's frame in l; a visitor's copy; hits captured since
#endif
        storyBoss->tick(l,crowd->client(),now);
#ifndef MOD_FAKE_NETWORK
        if(auto* g=bossGlueGet())g->storyBodies(storyBoss->role()==mod::storyboss::Role::Owner,l.kind,l.parts);   // the bodies its attacks are read from (enemyattack.h)
        // The story catcher's skeleton: the owner says its pose, a visitor's asleep copy shows it.
        catcherPosesStory={};
        if(auto* g=bossGlueGet();g&&config.groupBossMirror){
            const uint64_t owner=storyBoss->owner(),key=mod::catchercopy::poseKey(owner,mod::catchercopy::StoryCatcherKey);
            if(storyBoss->role()==mod::storyboss::Role::Owner&&g->storyPoseMine())catcherPosesStory.mine[key]=g->storyPoseMine();
            else if(storyBoss->role()==mod::storyboss::Role::Visitor&&owner&&g->storyPoseCopy()){catcherPosesStory.puppets[key]=g->storyPoseCopy();catcherPosesStory.authority[key]=owner;catcherPosesStory.actors[key]=g->storyPoseCopyActor();}}
#endif
#ifndef MOD_FAKE_NETWORK
        if(auto* g=bossGlueGet())g->syncScale(l,*storyBoss,now);   // refresh A4 applier scale after new reports/role changes, before OnMsgEntityUpdate
#endif
#ifndef MOD_FAKE_NETWORK
        // The actor units once per refused BossBattle, when it is refused (not while a fight is still starting).
        if(storyBoss->counters().refusedUnknown!=refusedBefore&&!storyBossUnitsDumped){
            storyBossUnitsDumped=true;
            auto units=mod::storyboss::actorUnitsSummary(*sampler,sampler->base);
            if(!units.empty())note(("STORYBOSS actor units during refused BossBattle (vtable:actors):"+units+"\n").c_str());
        }else if(!l.inBoss)storyBossUnitsDumped=false;
#endif
        for(auto& line:storyBoss->takeNotices()){
            storyLines.push_back(wide(line));
        }
    }
    void Runtime::listenCatchEdges(std::function<void(const mod::catchfeed::Edge&)> l){catchFeedState->feed.listen(std::move(l));}
    void Runtime::onCatchEdge(const mod::catchfeed::Edge& e){
        catchFeedState->outcomes.onEdge(e);
        if(fights)fights->onCatchEdge(e);
        if(storyBoss)storyBoss->onCatchEdge(e);
        // Wake consumers to read the updated fight state on this/next tick rather than waiting for poll intervals.
        fightsReadAt=0;fightCatchersSeen.clear();catcherPosesFights={};catcherPosesStory={};storyBossReadAt=0;jobFightAt=0;
    }
    void Runtime::resetCatchConsumers(){
        catchFeedState->outcomes.reset();
        if(fights)fights->resetCatchEdges();
        if(storyBoss)storyBoss->resetCatchEdges();
        if(jobGlue)jobGlue->resetCatchOutcomes();
    }
    mod::jobs::CatchOutcome Runtime::catchOutcomeOf(uint32_t id,uint64_t now) const {
        if(!config.catchFeed)return mod::jobs::CatchOutcome::Unknown;
        switch(catchFeedState->outcomes.outcome(id,now)){
        case mod::catchfeed::Outcome::Defeated:return mod::jobs::CatchOutcome::Defeated;
        case mod::catchfeed::Outcome::Annihilated:return mod::jobs::CatchOutcome::Annihilated;
        default:return mod::jobs::CatchOutcome::Unknown;
        }
    }
    // The catcher notify feed (catchfeed.h): the hook goes in on the first tick that has the game's memory, the notifies it
    // queued and the fight records are read every 250 ms (at once when a notify came), and each edge is logged and given to the
    // listeners (fights, story bosses, jobs). Nothing here writes to the game apart from the one detour on the notify's entry.
    void Runtime::tickCatchFeed(uint64_t now){
        if(!config.catchFeed||!sampler)return;
        auto& st=*catchFeedState;
        if(!st.consumersWired){
            st.consumersWired=true;
            listenCatchEdges([this](const mod::catchfeed::Edge& e){onCatchEdge(e);});
        }
        if(!st.tried){
            st.tried=true;
#ifndef MOD_FAKE_NETWORK
            try{mod::catchfeed::install(*sampler);mod::catchfeed::arm(true);st.hooked=true;note("CATCHFEED hook in on the catcher notify (capture only: it queues the event and calls on)\n");}
            catch(const std::exception& e){st.why=e.what();note(("CATCHFEED the notify hook is unavailable: "+st.why+"; the fight records alone give spawns and ends\n").c_str());}
#endif
        }
        // Reset tracked ids and consumer state on a load or world change so old actor ids never match another world.
        const auto going=worldGoing();
        uint64_t manager=0;sampler->read(sampler->base+mod::game::DSCatcherManager::Slot,&manager,8);
        const uint64_t porter=anchorNow().entity;
        const bool worldChanged=(st.lastManager&&manager&&manager!=st.lastManager)||(st.lastPorter&&porter&&porter!=st.lastPorter);
        if(going.second||worldChanged){
            if(st.hooked)(void)mod::catchfeed::drain();
            st.feed.reset();resetCatchConsumers();
            st.lastManager=going.second?0:manager;st.lastPorter=going.second?0:porter;
            if(going.second)return;
        }else{
            if(manager)st.lastManager=manager;
            if(porter)st.lastPorter=porter;
        }
        std::vector<mod::catchfeed::Event> events;
        if(st.hooked)events=mod::catchfeed::drain();
        if(events.empty()&&now<st.readAt+250)return;
        st.readAt=now;
        st.outcomes.prune(now);
        const auto recs=mod::catchfeed::readRecords(*sampler,sampler->base);
        st.feed.step(events,recs?&*recs:nullptr,now);
        for(const auto& e:st.feed.take()){
            std::ostringstream o;
            o<<"CATCHFEED "<<mod::catchfeed::name(e.kind)<<" id 0x"<<std::hex<<e.id<<std::dec<<" type "<<unsigned(e.type)<<(e.source==mod::catchfeed::Source::Notify?" (notify":" (records")
             <<(e.late?", spawn not seen":"")<<(e.kind==mod::catchfeed::Kind::Gone&&(e.defeated||e.annihilated)?(e.defeated?", after a defeat":", after an annihilation"):"")<<")\n";
            note(o.str().c_str());
        }
        const auto& c=st.feed.counters();
        health.nowText("catch_feed",(st.hooked?std::to_string(mod::catchfeed::calls())+" notifies, ":std::string("records only (hook off), "))+std::to_string(c.spawns)+" spawns, "+std::to_string(c.gones)+" gone, "+std::to_string(st.feed.live())+" live");
        if(c.others!=st.logged.others||c.ignored!=st.logged.ignored||c.late!=st.logged.late||c.duplicates!=st.logged.duplicates||c.overflow!=st.logged.overflow||mod::catchfeed::lost()!=st.loggedCalls){
            st.logged=c;st.loggedCalls=mod::catchfeed::lost();
            noteLimited("catchfeed counters",30000,"CATCHFEED counters: "+std::to_string(c.notifies)+" notifies, "+std::to_string(c.others)+" other hashes (last 0x"+[&]{std::ostringstream h;h<<std::hex<<c.lastOther;return h.str();}()+"), "
                +std::to_string(c.duplicates)+" duplicates, "+std::to_string(c.ignored)+" ignored (no record), "+std::to_string(c.late)+" late, "+std::to_string(c.overflow)+" over the track limit, "+std::to_string(mod::catchfeed::lost())+" lost from the ring");
        }
    }
    std::filesystem::path Runtime::roadLedgerPath() const {
        const uint64_t h=common::fnv1a64(config.onlineServer,common::Fnv64ShortBasis);
        std::ostringstream n;n<<"roads-given-"<<std::hex<<h<<".txt";return modFolder.empty()?std::filesystem::path():modFolder/n.str();}
    void Runtime::tickGroupRoads(uint64_t now){
        if(!config.groupRoads||!sampler||now<groupRoadAt+mod::activeTimers().groupRoadsStepMs)return;
        groupRoadAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        if(!roadTried){roadTried=true;try{roadApi=mod::roads::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("ROAD unavailable: ")+e.what()+"\n").c_str());health.refuse("group_roads","roads others built do not count in your game here (the game's road calls differ)",mod::nowMs());}}
        if(!roadApi.give||!roadApi.missing)return;
        if(!roadLedgerRead){roadLedgerRead=true;auto p=roadLedgerPath();if(!p.empty()){std::ifstream f(p);std::stringstream b;b<<f.rdbuf();roadLedger=mod::roadshare::Ledger::load(b.str());}}
        auto asked=mod::roadshare::readAsked(*sampler,sampler->base);
        if(asked.size()!=roadAskedNoted){roadAskedNoted=asked.size();note(("ROADSRV the game holds "+std::to_string(asked.size())+" totals from the server\n").c_str());}
        if(asked.empty())return;
        auto gives=mod::roadshare::plan(asked,mod::roads::readPavers(*sampler,sampler->base),roadApi.missing,roadLedger);
        for(auto& g:gives){
            roadApi.give(g.paver,g.set);
            std::ostringstream o;o<<"ROADSRV gave paver "<<g.id<<" the others' materials:";for(auto n:g.set)o<<" "<<n;o<<"\n";note(o.str().c_str());}
        if(!gives.empty()){auto p=roadLedgerPath();if(!p.empty()){std::ofstream f(p,std::ios::trunc);f<<roadLedger.dump();}}
    }
    std::filesystem::path Runtime::supplyLedgerPath() const {
        const uint64_t h=common::fnv1a64(config.onlineServer,common::Fnv64ShortBasis);
        std::ostringstream n;n<<"repairs-applied-"<<std::hex<<h<<".txt";return modFolder.empty()?std::filesystem::path():modFolder/n.str();}
    void Runtime::tickGroupMaterials(uint64_t now){
        if(!config.groupMaterials||config.strandToken.empty()||!sampler)return;
        auto* courier=groupCourier();if(!courier)return;
        mod::groupsupply::take(supply,std::exchange(supplyReads,{}),supplyCount);
        if(now<supplyAt)return;
        supplyAt=now+mod::activeTimers().groupMaterialsStepMs;
        if(!cache.available||cache.gated||inEvent)return;
#ifdef MOD_FAKE_NETWORK
        if(!supplyApi){supplyApi=fakeSupply.api();note("SUPPLY on: materials and repairs put into structures are shared through the server\n");}
        auto all=fakeSupply.read();constexpr uint64_t settle=1000;
#else
        if(!supplyTried){supplyTried=true;try{supplyApi=mod::groupsupply::nativeApi(*sampler);note("SUPPLY on: materials and repairs put into structures are shared through the server\n");}
            catch(const std::exception& e){note((std::string("SUPPLY unavailable: ")+e.what()+"\n").c_str());health.refuse("group_materials","materials and repairs of shared structures stay in each game here (the game's supply calls differ)",mod::nowMs());}}
        if(!supplyApi)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
        auto all=mod::groupsupply::read(*sampler,sampler->base,imageSize);const uint64_t settle=mod::activeTimers().groupMaterialsSettleMs;
#endif
        // After a load the save's numbers arrive over the first looks: nothing is said until the porter has settled.
        auto anchor=anchorNow();if(anchor.entity!=supplyPorter){supplyPorter=anchor.entity;supplySettled=now+settle;}
        supply.ready(supplyPorter&&now>=supplySettled);
        if(!supplyLedgerRead){supplyLedgerRead=true;auto p=supplyLedgerPath();if(!p.empty()){std::ifstream f(p);std::stringstream b;b<<f.rdbuf();supplyLedger=mod::groupsupply::Ledger::load(b.str());}}
        auto st=mod::groupsupply::step(supply,supplyLedger,all,*supplyApi,supplyCount);
        for(auto& n:st.notes)note(n.c_str());
        for(auto& l:st.lines){supplyLines.push_back(l);if(supplyLines.size()>8)supplyLines.erase(supplyLines.begin());}
        if(st.ledgerChanged){auto p=supplyLedgerPath();if(!p.empty()){std::ofstream f(p,std::ios::trunc);f<<supplyLedger.dump();}}
        if(!st.say.empty())courier->send(std::move(st.say));
    }
    void Runtime::tickGroupWear(uint64_t now){
        if(!config.groupWear||config.strandToken.empty()||!sampler)return;
        auto* courier=groupCourier();if(!courier)return;
        wear.take(std::exchange(wearReads,{}),now,wearCount);
        if(now<wearAt)return;
        wearAt=now+mod::activeTimers().groupWearStepMs;
        if(!cache.available||cache.gated||inEvent)return;
        auto anchor=anchorNow();
#ifdef MOD_FAKE_NETWORK
        if(!wearApi){wearApi=mod::groupwear::sandboxApi(fakeSupply);note("WEAR on: the durability of shared structures is kept in step through the server\n");}
        auto all=fakeSupply.read();constexpr uint64_t settle=1000;const std::array<double,3> at{0,0,0};const std::array<double,3>* porter=&at;
#else
        if(!wearTried){wearTried=true;
            try{auto writable=mod::mulegoal::nativeWritable();auto poke=mod::mulegoal::nativePoke();
                wearApi=mod::groupwear::nativeApi(*sampler,[writable,poke](uint64_t a,const void* from,size_t n){if(!writable(a,n))return false;poke(a,from,n);return true;});
                note("WEAR on: the durability of shared structures is kept in step through the server\n");}
            catch(const std::exception& e){note((std::string("WEAR unavailable: ")+e.what()+"\n").c_str());health.refuse("group_wear","timefall wear is not kept in step with the others here (the game's wear calls differ)",mod::nowMs());}}
        if(!wearApi)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
        auto all=mod::groupsupply::read(*sampler,sampler->base,imageSize);const uint64_t settle=mod::activeTimers().groupWearSettleMs;
        const std::array<double,3> at=anchor.pose.position;const std::array<double,3>* porter=anchor.entity&&anchor.pose.available?&at:nullptr;
#endif
        // After a load the save's numbers arrive over the first looks: nothing is said or set until the porter has settled.
        if(anchor.entity!=wearPorter){wearPorter=anchor.entity;wearSettled=now+settle;}
        auto st=wear.step(all,porter,wearPorter&&now>=wearSettled,*wearApi,now,wearCount);
        for(auto& n:st.notes)note(n.c_str());
        if(!st.say.empty())courier->send(std::move(st.say));
    }
    void Runtime::tickGroupFootpaths(uint64_t now){
        if(!config.groupFootpaths||config.strandToken.empty()||!sampler)return;
        if(!footpathPoller){
            auto at=serverAt();if(!at)return;
            const std::string target=at->base+api::Footpaths,token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            footpathPoller=std::make_unique<mod::groupfootpaths::Poller>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);return mod::groupfootpaths::Result{r.status,r.body};},
                [this](const std::string& s){note(s.c_str());});
            note("FOOTPATH on: other players' walked paths are asked for as soon as the server has new ones\n");}
        for(auto& a:footpathPoller->reads())footpathRefresh.heard(a);
        if(now<footpathAt+mod::activeTimers().groupFootpathsStepMs)return;
        footpathAt=now;
        if(!cache.available||cache.gated||inEvent||!footpathRefresh.pending())return;
        const mod::groupfootpaths::Read read=[this](uint64_t a,uint8_t* o,size_t n){return sampler->read(a,o,n);};
        if(!footpathCodeChecked){footpathCodeChecked=true;const auto why=mod::groupfootpaths::checkCode(sampler->base,read);footpathCodeGood=why.empty();
            if(!footpathCodeGood){note(("FOOTPATH unavailable: "+why+"\n").c_str());health.refuse("group_footpaths","footpaths other players walked do not reach your game here (the game's code differs)",mod::nowMs());}}
        if(!footpathCodeGood)return;
        std::string why;auto manager=mod::groupfootpaths::readManager(sampler->base,read,why);
        if(!footpathRefresh.due(now,manager&&manager->state==0))return;
        auto writable=mod::mulegoal::nativeWritable();auto poke=mod::mulegoal::nativePoke();
        why=mod::groupfootpaths::askAgain(sampler->base,read,[&](uint64_t at,uint8_t v){if(!writable(at,1))return false;poke(at,&v,1);return true;});
        if(why.empty()||why=="the game asks already"){footpathRefresh.done(now);++footpathAsked;
            note(("FOOTPATH the server has new walks of others: the game asks for the walks near its porter ("+std::to_string(footpathAsked)+")\n").c_str());}
        else if(why!=footpathRefusal){footpathRefusal=why;note(("FOOTPATH not asked: "+why+"\n").c_str());}
    }
    void Runtime::levelsStep(const std::vector<mod::groupevents::Answer>& reads,uint64_t now,std::vector<mod::groupevents::Event>& out){
        bool any=false;for(auto& a:reads)for(auto& e:a.events)if(e.kind=="level")any=true;
        if(!any&&now<levelAt+mod::activeTimers().levelsStepMs)return;
        levelAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        if(!levelTried){levelTried=true;try{levelApi=mod::roads::nativeLevels(*sampler);}catch(const std::exception& e){note((std::string("LEVEL unavailable: ")+e.what()+"\n").c_str());health.refuse("group_roads","structure levels others reached do not reach you here (the game's level call differs)",mod::nowMs());}}
        if(!levelApi.raise)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
        auto all=mod::own_strand::readStructures(*sampler,sampler->base,imageSize);
        std::map<int64_t,const mod::own_strand::Structure*> byKey;for(auto& s:all)if(!s.online.empty()){
            if(config.groupZiplines&&s.record.type>=mod::ziplines::FirstType&&s.record.type<=mod::ziplines::LastType)continue;
            byKey[mod::groupevents::levelKey(s.online)]=&s;}
        for(auto& a:reads)for(auto& e:a.events){
            if(e.kind!="level")continue;
            auto f=byKey.find(e.key);if(f==byKey.end()||int64_t(f->second->record.level)>=e.value)continue;
            // Seen at the raised level: the rise it makes here is not told back to the server.
            auto done=levelApi.raise(f->second->record.object,uint32_t(e.value));levelSeen[e.key]=uint32_t(e.value);
            note(("LEVEL another player raised "+f->second->online+" to level "+std::to_string(e.value)+": "+done+"\n").c_str());}
        for(auto& [k,s]:byKey){
            const uint32_t lv=s->record.level;auto it=levelSeen.find(k);
            if(it==levelSeen.end()){levelSeen[k]=lv;continue;}
            if(lv>it->second){it->second=lv;
                if(levelPrimed){out.push_back({"level",k,int64_t(lv)});note(("LEVEL "+s->online+" rose to level "+std::to_string(lv)+" here -> server\n").c_str());}}}
        levelPrimed=true;
    }
    void Runtime::rainStep(const std::vector<mod::groupevents::Answer>& reads,uint64_t now,std::vector<mod::groupevents::Event>& out){
        for(auto& a:reads)for(auto& e:a.events)if(e.kind=="rain")groupRain.heard(e.key,e.value,now);
        if(now<rainCheckAt)return;rainCheckAt=now+mod::activeTimers().rainCheckStepMs;
        if(!cache.available||cache.gated||inEvent||!environmentReader)return;
        auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;
        const auto here=mod::puppet::transform(anchor.pose).position;
        auto o=environmentReader->read(here);std::optional<float> c;if(o.weatherAvailable&&std::isfinite(o.rainFromMap))c=o.rainFromMap;
        if(auto s=groupRain.report(now,here,c)){out.push_back({"rain",s->first,s->second});++rainSaid;}
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!rainTried){rainTried=true;try{rainApi=mod::weather::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("RAIN unavailable: ")+e.what()+"\n").c_str());health.refuse("share_environment","the host's weather is not shown here (the game's weather call differs)",mod::nowMs());}}
        if(rainApi)for(auto& p:groupRain.apply(now,here))if(rainApi->influence(mod::weather::Mode::Rain,p.at,mod::groupweather::Radius,mod::groupweather::Lifetime,1+unsigned(p.slot)))++rainPlaced;
#endif
        if(now>=rainNotedAt+30000&&(rainSaid||rainPlaced)){rainNotedAt=now;std::ostringstream x;
            x<<"RAIN said for this porter's ground "<<rainSaid<<" times, others' rain placed here "<<rainPlaced<<" times; the map here "<<(c?std::to_string(*c):std::string("unread"))<<"\n";note(x.str().c_str());}
    }

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
