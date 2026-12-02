#include "runtime.h"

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
            catch(const std::exception& e){note((std::string("TRAVEL unavailable: ")+e.what()+"\n").c_str());}}}
#endif
        if(travelMover){auto line=travelMover->tick(now);if(!line.empty()){note(("TRAVEL "+line).c_str());chatLines.emplace_back(travelMover->stage()==mod::join::Mover::Stage::Done?u"Travel complete.":u"Travel landing check failed. See the co-op log.");}}
        if(travelMenu)if(auto id=travelMenu->tick(inWorldNow(),now)){
            const bool busy=travelMover&&travelMover->stage()==mod::join::Mover::Stage::Settling;
            if(!busy){travelWanted=*id;travelNextPoll=0;chatLines.emplace_back(u"Asking the server for travel...");}}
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
                if(!granted){chatLines.emplace_back(got.status==429?u"Travel is cooling down.":u"Travel refused or the server did not answer.");note(("TRAVEL request refused: HTTP "+std::to_string(got.status)+"\n").c_str());}
                else{
                    std::vector<std::array<double,3>> positions;uint64_t manager=0;bool known=false;
                    if(sampler->readStrict(sampler->base+0x7bf4960,&manager,8)&&manager){
                        // Refuse a partially readable table: readTable's normal per-record fallback is for display only.
                        std::vector<uint8_t> raw(mod::structures::MaxRecords*mod::structures::Stride);
                        known=sampler->readStrict(manager+mod::structures::TableEnd-raw.size(),raw.data(),raw.size());
                        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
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
                        }catch(const std::exception& e){note((std::string("TRAVEL unavailable: ")+e.what()+"\n").c_str());chatLines.emplace_back(u"Travel is unavailable on this game build.");}
#else
                        chatLines.emplace_back(u"Travel native move unavailable in this build.");
#endif
                    }else{chatLines.emplace_back(u"Travel refused: player state, stale answer or landing near a structure.");note("TRAVEL refused local state, answer age, region or landing\n");}
                }
                travelPending.clear();
            }else{
                travelAnswer=got.status==200?mod::travel::parse(got.body):mod::travel::Answer{};travelLastAnswer=now;
                for(auto& line:travelAnswer.news)chatLines.emplace_back(line);
            }
        }
        if(now<travelNextPoll)return;
        auto at=serverAt();if(!at)return;
        if(travelMover&&travelMover->stage()==mod::join::Mover::Stage::Settling)travelWanted.clear();
        travelPending=std::move(travelWanted);travelWanted.clear();
        if(!travelPending.empty()){travelDecision.request(travelPending,now);travelEntity=anchorNow().entity;}
        const auto data=mod::travel::body(travelState(now),travelPending);const auto a=*at;const auto token=config.strandToken;
        travelNextPoll=now+mod::travel::pollMs(travelAnswer,!travelPending.empty());
        travelRead=std::async(std::launch::async,[a,token,data]{return mod::strand::post(a.address,a.port,a.base+"/coop/travel",token,data,mod::strand::ConnectMs);});
    }
    bool Runtime::infoKeyFree() const {return keyFree(mod::serverinfo::Key);}
    void Runtime::tickChat(uint64_t now){
        if(!config.chat||!sampler)return;
        if(!chatHud){
#ifndef MOD_FAKE_NETWORK
            if(chatHudTried)return;
            auto* sp=&*sampler;if(!chatHudJob.ready([sp]{return mod::help::nativeApi(*sp);}))return;
            chatHudTried=true;
            try{chatHud=chatHudJob.job.get();}catch(const std::exception& e){note((std::string("CHAT unavailable: ")+e.what()+"\n").c_str());return;}
#else
            mod::help::Api a;a.show=[this](const std::u16string&,const std::u16string& text,const mod::help::Place&){fakeTelop=text;return true;};a.hide=[this]{fakeTelop.clear();};chatHud=a;
#endif
        }
        if(!chatLink){
            auto at=serverAt();if(!at){note("CHAT unavailable: no server address\n");config.chat=false;return;}
            const std::string target=at->base+"/coop/chat",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            chatLink=std::make_unique<mod::chat::Link>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);return mod::chat::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::chat::Result{r.status,r.body};});
            mod::chat::Hud hud;auto api=*chatHud;mod::help::Place place;place.y=700;
            hud.show=[api,place](const std::u16string& title,const std::u16string& text){return api.show(title,text,place);};hud.hide=api.hide;
            chatBox=std::make_unique<mod::chat::Box>(hud,mod::chat::nativeKeyboard(),[this](const std::string& line){chatLink->say(line);},[this](const std::string& row){note(row.c_str());});
            note(keyFree(mod::chat::Key)?"CHAT on: Y\n":"CHAT off: Y is another key of this game's config\n");
        }
        for(auto& line:chatLink->takeColoured())chatLines.push_back(line);
        std::vector<mod::chat::Press> scripted;
        if(commandWaiting(chatCommand)){
            auto text=takeCommand(chatCommand);std::istringstream in(text);std::vector<std::string> words;std::string w;while(in>>w)words.push_back(w);
            if(words.size()<2||words.back()!=mod::runStamp())note("CHAT ignored command for another process\n");
            else if(words[0]=="open")chatOpenCommand=true;
            else if(words[0]=="enter")scripted.push_back({mod::chat::Press::Enter,0});
            else if(words[0]=="esc")scripted.push_back({mod::chat::Press::Escape,0});
            else if(words[0]=="type"&&words.size()==3)for(char c:words[1])scripted.push_back({mod::chat::Press::Char,c=='_'?u' ':char16_t(static_cast<unsigned char>(c))});
        }
        bool pressed=chatEdge.pressed(keyFree(mod::chat::Key)&&modKey(mod::chat::Key),now)||chatOpenCommand;chatOpenCommand=false;
        const auto seen=chatLink->counters();
        if(pressed&&seen.reads&&!seen.on){chatLines.emplace_back(u"Text chat is off on this server.");pressed=false;}
        const bool active=pressed||chatBox->typing();
        const bool allowed=active&&inWorldNow()&&!spectating()&&(!quickWheel||!quickWheel->open())&&(chatBox->typing()||!dialogApi||!config.testMode.on&&!config.serverInfo||dialogApi->free());
        chatBox->tick(pressed,mod::marker::keyDown(mod::chat::Key),allowed,scripted);
        chatTyping.store(chatBox->typing(),std::memory_order_relaxed);
    }
    void Runtime::tickQuickChat(uint64_t now){
        if(!config.quickChat||!sampler||!chatHud||!chatLink)return;
        if(!quickWheel){
            mod::quickchat::Hud hud;auto api=*chatHud;mod::help::Place place;place.y=360;
            hud.show=[api,place](const std::u16string& title,const std::u16string& text){return api.show(title,text,place);};hud.hide=api.hide;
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
        if(quickOffEdge.pressed(in.held&&seen.reads&&!seen.on,now))chatLines.push_back(mod::colours::Text(u"Text chat is off on this server."));
        const bool chatAllowed=!seen.reads||seen.on;
        in.allowed=chatAllowed&&inWorldNow()&&(!chatBox||!chatBox->typing())&&(!dialogApi||(!config.testMode.on&&!config.serverInfo)||dialogApi->free());
        const bool wasOpen=quickWheel->open();
        const unsigned picked=quickWheel->tick(now,in);
        if(wasOpen!=quickWheel->open()&&quickNative.setActive)quickNative.setActive(quickWheel->open());
        if(picked){
            if(const char* text=mod::quickchat::line(picked)){
                chatLink->say(text);++quickChatSent;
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
            catch(const std::exception& e){note((std::string("SPECTATE unavailable: ")+e.what()+"\n").c_str());return;}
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
            try{spectateHud=spectateHudJob.job.get();}catch(const std::exception&){}
#else
            mod::help::Api a;a.show=[this](const std::u16string&,const std::u16string& text,const mod::help::Place&){fakeTelop=text;return true;};a.hide=[this]{fakeTelop.clear();};spectateHud=a;spectateHudTried=true;
#endif
        }
        if(!spectator){
            mod::spectate::HudCaption hud;
            if(spectateHud){
                auto api=*spectateHud;mod::help::Place place;place.y=700;
                hud.show=[api,place](const std::u16string& title,const std::u16string& text){return api.show(title,text,place);};
                hud.hide=api.hide;
            }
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
            t.body=otherBodies?otherBodies->entity(s.id):0;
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
            try{mod::mapicons::install(*sampler,board);note("MAP on\n");}catch(const std::exception& e){note((std::string("MAP unavailable: ")+e.what()+"\n").c_str());config.playerMap=false;return;}
#else
            note("MAP on\n");
#endif
        }
        if(!mapLink){
            auto at=serverAt();if(!at){note("MAP unavailable: no server address\n");config.playerMap=false;return;}
            const std::string target=at->base+"/coop/map",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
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
        if((!distant&&!pings&&!watch&&!help&&!jobsMarked)||!sampler||hudFailed)return;
        static mod::hudmarkers::Board board;   // the HUD's job reads it for as long as the game runs
        if(!hudHooked&&inWorldNow()){hudHooked=true;
#ifndef MOD_FAKE_NETWORK
            try{mod::hudmarkers::attach(pingBoard());if(help)mod::hudmarkers::attachHelp(helpBoard());mod::hudmarkers::install(*sampler,board);note("HUD markers on\n");}
            catch(const std::exception& e){note((std::string("HUD markers unavailable: ")+e.what()+"\n").c_str());hudFailed=true;return;}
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
        std::optional<std::array<double,3>> here;if(cache.available)here=std::array<double,3>{cache.local.position[0],cache.local.position[2],cache.local.position[1]};
        auto marks=mod::hudmarkers::marks(p,gameArea,drawn,here?&*here:nullptr,mod::hudmarkers::MaxMarks);board.publish(marks);
        if(hudNames)farNamesNow=mod::hudmarkers::farNames(p,marks,hudNames);else farNamesNow.clear();
        const auto seen=mod::hudmarkers::stats();
        if(seen.frames!=hudNotedFrames&&now>=hudNotedAt+10000){hudNotedFrames=seen.frames;hudNotedAt=now;std::ostringstream o;
            o<<"HUD markers: "<<marks.size()<<" far players ("<<drawn.size()<<" drawn as bodies), HUD frames "<<seen.frames<<" records added "<<seen.added<<" kept "<<seen.kept
             <<" icon "<<unsigned(mod::hudmarkers::iconSource())<<" restyled "<<seen.restyled<<" names "<<farNamesNow.size()<<"\n";note(o.str().c_str());}
    }
    mod::mapicons::Board& Runtime::pinsBoard(){static mod::mapicons::Board b;return b;}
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
                try{mod::mapicons::install(*sampler,none);}catch(const std::exception& e){note((std::string("PINS unavailable: ")+e.what()+"\n").c_str());config.groupMarkers=false;return;}}
#endif
            mod::mapicons::attach(pinsBoard(),mod::groupmarkers::DefaultKind);pinsHooked=true;
            note("PINS on: the others' map markers on this map, this player's said to the server\n");
        }
        if(!pinsLink){
            auto at=serverAt();if(!at){note("PINS unavailable: no server address\n");config.groupMarkers=false;return;}
            const std::string target=at->base+"/coop/pins",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;auto where=pinsWhere;
            pinsLink=std::make_unique<mod::groupmarkers::Link>(
                [=]{std::string q;
                    if(where->known.load(std::memory_order_relaxed)){std::ostringstream o;o<<"?x="<<where->x.load(std::memory_order_relaxed)<<"&y="<<where->y.load(std::memory_order_relaxed);if(auto a=where->area.load(std::memory_order_relaxed))o<<"&area="<<a;q=o.str();}
                    auto r=mod::strand::get(address,port,target+q,token,mod::strand::ConnectMs);return mod::groupmarkers::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::groupmarkers::Result{r.status,r.body};},
                pinsBoard());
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
    void Runtime::tickBoard(uint64_t now){
        if(!config.groupBoard||!sampler)return;
        if(!deliveryBoard){
            auto at=serverAt();if(!at)return;
#ifndef MUTANT_BOARD_BASE
            const std::string target=at->base+"/coop/board";
#else
            const std::string target="/coop/board";
#endif
            const auto token=config.strandToken;const auto a=*at;
            deliveryBoard=std::make_unique<mod::board::Link>(
                [a,target,token]{auto r=mod::strand::get(a.address,a.port,target,token,mod::strand::ConnectMs);return mod::board::Result{r.status,r.body};},
                [a,target,token](const std::string& body){auto r=mod::strand::post(a.address,a.port,target,token,body,mod::strand::ConnectMs);return mod::board::Result{r.status,r.body};});
            note("BOARD on: deliveries on the server/player page (P)\n");}
        if(now<boardAt+mod::activeTimers().boardReadMs||!inWorldNow())return;
        boardAt=now;
        if(auto snapshot=mod::board::read(*sampler,sampler->base))deliveryBoard->publish(*snapshot);
    }
    void Runtime::tickServerInfo(uint64_t now){
        if((!config.serverInfo&&!config.groupBoard)||!sampler||!dialogReady())return;
        if(!infoScreen){
            mod::serverinfo::Fetch fetch;
            if(config.travel)fetch.travel=[this]{travelOpen=true;};
            if(auto at=serverAt()){
#ifndef MUTANT_SERVERINFO_BASE
                const std::string target=at->base+"/coop/policy";
#else
                const std::string target="/coop/policy";
#endif
                // With player_stats: the leaderboards too, with the notice token (playerstats.h); both reads within WaitMs.
                fetch.start=[this,a=*at,target,token=config.playerStats?config.strandToken:std::string()]{infoRead=std::async(std::launch::async,[a,target,token]{
                    auto policy=mod::strand::get(a.address,a.port,target,std::string(),token.empty()?mod::strand::ConnectMs:mod::playerstats::ReadMs);
                    if(policy.status==200&&!token.empty()){
                        auto stats=mod::strand::get(a.address,a.port,a.base+"/coop/stats",token,mod::playerstats::ReadMs);
                        if(stats.status==200)policy.body=mod::playerstats::withLeaderboard(policy.body,stats.body);
                    }
                    return policy;});};
                fetch.poll=[this]()->std::optional<std::string>{
                    if(!infoRead.valid()||infoRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return std::nullopt;
                    auto got=infoRead.get();return got.status==200?got.body:std::string();};
            }
            infoScreen=std::make_unique<mod::serverinfo::Screen>(*dialogApi,fetch,[this](const std::string& row){note(row.c_str());});
            note(infoKeyFree()?"SERVERINFO on: P\n":"SERVERINFO off: P is another key of this game's config\n");
        }
        mod::serverinfo::Facts f;f.group=config.group;f.server=!config.onlineServer.empty();f.partner=partnerName;f.partnerHere=core&&core->connected();
        for(auto& s:othersShown)if(s.visible&&!s.name.empty()){f.nearby.push_back(s.name);f.nearbyColours.push_back(playerColour(s.id));}
        if(deliveryBoard)f.deliveries=deliveryBoard->picture();
        infoScreen->tick(infoEdge.pressed(infoKeyFree()&&modKey(mod::serverinfo::Key),now),inWorldNow()&&!(travelMenu&&travelMenu->active()),f,now);
    }
    std::optional<std::array<double,3>> Runtime::labelPoint(uint64_t body) {
        uint64_t flags=0;if(!body||!sampler->read(body+mod::gear::Flags,&flags,8)||!(flags&mod::gear::FlagVisible))return std::nullopt;
        auto pose=mod::puppet::readEntityPose(*sampler,body);if(!(pose.available&&pose.coherent))return std::nullopt;
        std::array<double,3> at=pose.position;at[2]+=2.1;return at;
    }
    void Runtime::makeTags(mod::nametag::Api api) {
        nameTags=std::make_unique<mod::nametag::Tags>(std::move(api),[this](uint64_t body){return labelPoint(body);},[this](const std::string& row){note(row.c_str());});
    }
    uint32_t Runtime::playerColour(uint64_t id) const {return config.playerColours&&playerColours?playerColours->get(id):0;}
    void Runtime::tickPlayerColours(){
        if(!config.playerColours)return;
        if(playerColours){auto now=playerColours->roster();if(now!=coloursLogged){coloursLogged=std::move(now);note(mod::colours::describe(coloursLogged).c_str());}return;}
        if(auto at=serverAt()){
            const auto target=at->base+"/coop/colours",token=config.strandToken;const auto address=at->address;const auto port=at->port;
            playerColours=std::make_unique<mod::colours::Link>([=]{auto r=mod::strand::get(address,port,target,token,mod::strand::ConnectMs);return mod::colours::Result{r.status,r.body};});
        }
    }
    void Runtime::tickTag(uint64_t body,const mod::puppet::Anchor& anchor) {
        // This player's name goes to the partner on every connection (both ends send; each shows the other's).
        if(core)for(auto& e:nameTx.tick(config.nickname,core->connected()&&partnerMode()))core->queueCargo(e);
        const bool bodyTags=tagTest||config.partnerTag;   // far players' names (farNamesNow) are a lab test of their own
        if(!bodyTags&&farNamesNow.empty()){if(nameTags)nameTags->tick(false,{});return;}
#ifndef MOD_FAKE_NETWORK
        if(!nameTags&&!tagTried){auto* sp=&*sampler;if(!tagJob.ready([sp]{return mod::nametag::nativeApi(*sp);}))return;
            tagTried=true;
            try{makeTags(tagJob.job.get());}
            catch(const std::exception& e){note((std::string("TAG unavailable: ")+e.what()+"\n").c_str());}}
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
        // The partner (key 0), while his body is there and shown.
        if(bodyTags&&body&&!inEvent&&labelPoint(body)){
            auto name=mod::nametag::fromUtf8(partnerName);if(name.empty())name=u"Partner";
            // With partner_vitals: his blood, stamina and state after the name (signals.h), a new text at most every 2 s.
            if(config.partnerVitals)name=tagPacer.text(mod::nowMs(),name,vitalsRx.current(core&&core->connected()));
            named.push_back({0,body,std::move(name),std::nullopt});
        }
        // Every other player whose body exists (key: the player's id), with the name that player sent.
        if(bodyTags&&otherBodies)for(auto& n:mod::others::labels(othersShown,*otherBodies))named.push_back(std::move(n));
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
                if(auto phrase=quickBubbles.active(n.key,at))n.name=mod::quickchat::tagText(n.name,*phrase);}
            quickBubbles.keep(kept);}
        // The nearest far players (not drawn here) at their place on the map, after the bodies in the limit's choice
        // since they are farther (hudmarkers::farNames; key: the mark's id).
        for(auto& f:farNamesNow)named.push_back({f.key,0,f.name,f.at,playerColour(f.player)});
        for(auto& n:named)if(n.body)n.colour=playerColour(n.key);
        nameTags->limit(tagLimit);
        nameTags->tick(!inEvent,named,anchor.pose.available&&anchor.pose.coherent?&anchor.pose.position:nullptr);
    }
    void Runtime::makeMarkers() {
#ifdef MOD_FAKE_NETWORK
        note("MARKER unavailable: the fake world has no map markers\n");
#else
        try{markers=std::make_unique<mod::marker::Markers>(mod::marker::nativeApi(*sampler),[this](const std::string& row){note(row.c_str());});
            markers->setRefBase((nonce()>>32)<<20);}
        catch(const std::exception& e){note((std::string("MARKER unavailable: ")+e.what()+"\n").c_str());}
#endif
    }
    void Runtime::tickMarkers(uint64_t now) {
        auto stamp=mod::runStamp();bool ping=false;
        // partner_marker: the pin and the partner's pings from the start; no ping key (whether V is free is unverified).
        if(config.partnerMarker&&!markerConfigDone&&!markers){
#ifndef MOD_FAKE_NETWORK
            auto* sp=&*sampler;
            if(markerJob.ready([sp]{return mod::marker::nativeApi(*sp);})){markerConfigDone=true;   // checked beside the game
                try{markers=std::make_unique<mod::marker::Markers>(markerJob.job.get(),[this](const std::string& row){note(row.c_str());});
                    markers->setRefBase((nonce()>>32)<<20);}
                catch(const std::exception& e){note((std::string("MARKER unavailable: ")+e.what()+"\n").c_str());}
                if(markers){markers->enable(true);pingKey=0;note("MARKER on (config), no ping key\n");}}
#else
            markerConfigDone=true;makeMarkers();
#endif
        }
        else if(config.partnerMarker&&!markerConfigDone){markerConfigDone=true;markers->enable(true);pingKey=0;note("MARKER on (config), no ping key\n");}
        if(commandWaiting(markerCommand)) {
            auto text=takeCommand(markerCommand,"marker");
            if(text=="on "+stamp+"\n"||text=="off "+stamp+"\n") {
                bool on=text[1]=='n';
                if(on&&!markers)makeMarkers();
                if(markers){markers->enable(on);pingKey=on?0x42:0;}   // B: V is the game's Melee (game_offsets.md, "Keys")
            }
            else if(text=="ping "+stamp+"\n")ping=true;
            else if(auto vk=mod::puppet::parseCargoCommand(text,stamp,"key");vk&&*vk<=0xfe&&*vk!=mod::bugmark::Key){pingKey=*vk;note(("MARKER ping key "+std::to_string(*vk)+"\n").c_str());}
            else note("MARKER ignored command for another process\n");
        }
        auto incoming=std::move(pingIn);pingIn.clear();
        if(!markers||!markers->enabled()){if(!incoming.empty())note("MARKER partner ping ignored (off)\n");return;}
        auto anchor=anchorNow();
        bool hidden=inEvent||(anchor.entity&&twin&&doubleBusy(anchor.entity));   // event, private room, cargo menu
        std::optional<std::array<double,3>> partner;
        if(partnerMode()&&cache.remote.visible&&core&&core->connected()){auto& p=cache.remote.state.position;partner=std::array<double,3>{p[0],p[2],p[1]};}   // adapter -> game axes
        for(auto& e:incoming)markers->partnerPing({e.ref,{e.position[0],e.position[2],e.position[1]}},now);
        if(pingEdge.pressed(pingKey&&modKey(pingKey),now))ping=true;
        if(ping) {
            if(!anchor.entity||!anchor.pose.available)note("MARKER ping refused: no porter\n");
            else if(auto p=markers->localPing(anchor.pose.position,now)) {
                if(core&&core->connected()){ds::CargoEvent e;e.type=5;e.ref=p->ref;e.position={p->position[0],p->position[2],p->position[1]};core->queueCargo(e);   // game -> adapter axes
                    note(("MARKER ping "+std::to_string(p->ref)+" -> partner\n").c_str());}
                else note(("MARKER ping "+std::to_string(p->ref)+" shown here only (no partner)\n").c_str());
            }
        }
        std::optional<std::array<double,3>> local;if(anchor.entity&&anchor.pose.available)local=anchor.pose.position;
        markers->tick(now,partner,hidden,local);
    }
    void Runtime::tickCarry(uint64_t now) {
        // The same read serves the partner (carry_visual) and the other players (others_carry): each has senders of its own.
        bool forOthers=config.othersCarry&&others;
        if((!config.carryVisual&&!forOthers)||!core||!sampler||now-carryReadAt<250)return;
#ifndef MOD_FAKE_NETWORK
        if(!cargoManagerSlot)return;
#endif
        carryReadAt=now;uint64_t manager=0;std::optional<mod::carry::Summary> read;
        auto anchor=anchorNow();
        if(anchor.entity&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
            if(auto items=mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager))read=mod::carry::summarise(*items);
#ifdef MOD_FAKE_NETWORK
        if(anchor.entity&&fakeCarried)read=*fakeCarried;   // the fake porter's load (mod_test_set_carry)
#endif
        std::string d=read?"porter carries "+mod::carry::describe(*read):anchor.entity?"porter's carrier unreadable (layout or vtable check failed)":"";
        if(!d.empty()&&d!=carryLast){carryLast=d;note(("CARRY "+d+"\n").c_str());}
        if(config.carryVisual)for(auto& e:carry.tick(read,core->connected()&&partnerMode(),now,carrySink)){core->queueCargo(e);++carrySent;}
        // Where the cases sit, measured from this porter's backpack (found by the gear read), twice a second.
        std::optional<std::vector<mod::carryplace::Placed>> placedNow;   // only on the passes that measured
        if(now-placeReadAt>=500&&anchor.entity&&manager&&ownBackpack){
            placeReadAt=now;auto pack=mod::puppet::readEntityPose(*sampler,ownBackpack);
            if(pack.available&&pack.coherent){
                auto placed=mod::carryplace::readPlaced(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager,mod::puppet::transform(pack));
                placedNow=placed;
                if(config.carryVisual){
                    auto events=placeTx.observe(placed,core->connected()&&partnerMode(),now);
                    for(auto& e:events){core->queueCargo(e);++placeSent;}
                    if(!events.empty())note(("CARRY this porter's "+std::to_string(placed?placed->size():0)+" cases with their places -> partner\n").c_str());
                }
            }
        }
        if(forOthers){auto sent=others->carries(read,placedNow,now);if(sent)note(("CARRY "+std::to_string(sent)+" events of what this porter carries -> other players\n").c_str());}
        if(!config.carryVisual)return;   // the cart's cases are the partner path's only
        // The cases on the cart he tows (the nearest attached one, as carts.h sends first), relative to that cart.
        if(config.partnerCart&&now-cartPlaceReadAt>=500&&anchor.entity&&anchor.pose.available&&manager){
            cartPlaceReadAt=now;auto here=mod::puppet::transform(anchor.pose).position;auto shown=cartDisplay.ids();
            const mod::carts::Cart* best=nullptr;double bestD=1e18;auto all=mod::carts::read(*sampler,sampler->base);
            for(auto& c:all){if(!c.attached||shown.count(c.id))continue;double d=0;for(int k=0;k<3;++k)d+=(c.position[k]-here[k])*(c.position[k]-here[k]);if(d<bestD){bestD=d;best=&c;}}
            std::optional<std::vector<mod::carryplace::Placed>> onCart=std::vector<mod::carryplace::Placed>{};
            if(best){mod::puppet::Transform t;t.position=best->position;t.rotation=best->rotation;onCart=mod::carryplace::readCarrier(*sampler,best->carrier,manager,t);}
            auto events=cartPlaceTx.observe(onCart,core->connected()&&partnerMode(),now);
            for(auto& e:events)core->queueCargo(e);
            if(!events.empty())note(("CART this porter's cart carries "+std::to_string(onCart?onCart->size():0)+" cases -> partner\n").c_str());
        }
    }
    void Runtime::tickStructures(uint64_t now) {
        if(!core||!sampler)return;   // like tickCargo: watched while the partner is away, sent when it connects
        bool coop=partnerMode()&&construct;
        // Incoming structures arrive with the cargo events (type 3); tickCargo hands them over in structIn.
        uint64_t manager=0;std::vector<mod::structures::Record> records;
        auto table=[&]()->const std::vector<mod::structures::Record>&{
            if(records.empty()&&sampler->read(sampler->base+0x7bf4960,&manager,8)&&manager){
                if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
                auto t0=mod::nowUs();records=mod::structures::readTable(*sampler,manager,sampler->base,imageSize);
                if(!structTimed){structTimed=true;std::ostringstream o;o<<"STRUCT table read: "<<records.size()<<" records, "<<(mod::nowUs()-t0)/1000.<<" ms\n";note(o.str().c_str());}}
            return records;};
        for(auto& e:structIn) {
            if(!coop){note("STRUCT partner structure ignored (not in peer mode)\n");continue;}
            std::array<double,3> game{e.position[0],e.position[2],e.position[1]};   // adapter -> game axes
            auto b=mod::structures::unpack(e.item,game,e.yaw);auto net=mod::structures::netVariant(b.type);
            if(!net){note(("STRUCT partner type "+std::to_string(b.type)+" has no Net variant; ignored\n").c_str());continue;}
            netCopies.built(e.ref,*net,b.position);
#ifndef MOD_MUTANT_STRUCTURE_TWICE
            // Already here: as the partner's copy from an earlier session, or as this porter's own (two players on
            // copies of one save both have it).
            if(mod::structures::standing(table(),*net,b.position)||mod::structures::standing(table(),b.type,b.position)){note(("STRUCT partner structure ref "+std::to_string(e.ref)+" already stands here\n").c_str());continue;}
#endif
            mod::puppet::Transform t;t.position=b.position;t.rotation=mod::structures::rotation(b.yaw,b.pitch,b.roll);
            // Through the request without the wait for a build effect, so heavy structures stand at once (double.cpp);
            // the export (which sets that wait) only where the request functions were not recognised.
            if(constructRequest)constructRequest(*net,t,{});else construct(*net,t,false);
            ++structMade;
            std::ostringstream o;o<<"STRUCT created partner type "<<int(b.type)<<" as "<<int(*net)<<" ref "<<e.ref<<" at "<<b.position[0]<<","<<b.position[1]<<","<<b.position[2]<<"\n";note(o.str().c_str());
        }
        structIn.clear();
        if(!coop)levelIn.clear();
        if(!coop||now-structReadAt<500)return;
        structReadAt=now;
        if(!structIdBase)structIdBase=(nonce()>>32)<<20;
        records.clear();if(table().empty())return;
        // On joining, and after a save was loaded: the structures the save already has go to the partner too
        // (share_saved_structures); the partner skips those that already stand there.
        { auto anchor=anchorNow();bool linked=core->connected();
          if(anchor.entity!=structPorter){structPorter=anchor.entity;structSettled=now+10000;structTell=true;}
          if(linked&&!structLinked)structTell=true;
          structLinked=linked;
          if(structTell&&linked&&structPorter&&now>=structSettled){
              structTell=false;levelTell=true;
              if(config.shareSavedStructures){
                  auto all=structSync.everything(records);
                  for(auto& b:all){ds::CargoEvent e;e.type=3;e.item=mod::structures::pack(b);e.ref=structIdBase+b.id;e.yaw=b.yaw;e.position={b.position[0],b.position[2],b.position[1]};core->queueCargo(e);++structSent;}
                  std::ostringstream o;o<<"STRUCT this world's "<<all.size()<<" structures -> partner\n";note(o.str().c_str());
              }
          } }
        // Upgrades: a structure that rose a level here (this porter's, or the partner's copy) goes to the partner;
        // what the partner reports is raised here once the structure stands, with the game's own routine for
        // materials from other players.
        if(!levelTried){levelTried=true;try{levelApi=mod::roads::nativeLevels(*sampler);}catch(const std::exception& e){note((std::string("STRUCT upgrades unavailable: ")+e.what()+"\n").c_str());}}
        if(levelApi.raise){
            std::vector<mod::structures::LevelSync::Level> seen;std::map<uint64_t,const mod::structures::Record*> byRef;
            for(auto& r:records){
                if(r.state!=1&&r.state!=2)continue;                       // built (in or out of range)
                std::optional<uint64_t> ref;
                if(r.id>=mod::structures::PlayerFirst&&r.id<mod::structures::NetFirst)ref=structIdBase+r.id;
                else if(r.id>=mod::structures::NetFirst)ref=netCopies.refAt(r.type,r.at.position);
                if(!ref||r.level<1||r.level>mod::structures::LevelSync::MaxLevel)continue;
                seen.push_back({*ref,r.level});byRef[*ref]=&r;
            }
            auto tell=[&](const mod::structures::LevelSync::Level& l){ds::CargoEvent e;e.type=LevelWire;e.item=l.level;e.ref=l.ref;core->queueCargo(e);++structSent;};
            // Materials delivered here (item 100 + kind, the amount in the position) go to the same structure there.
            { std::vector<mod::structures::MaterialSync::Have> have;for(auto& [ref,r]:byRef)have.push_back({ref,r->own});
              for(auto& d:materialSync.observe(have)){
                  ds::CargoEvent e;e.type=LevelWire;e.item=100u+d.kind;e.ref=d.ref;e.position={double(d.amount),0,0};core->queueCargo(e);++structSent;
                  std::ostringstream o;o<<"STRUCT "<<d.amount<<" of material "<<int(d.kind)<<" delivered to ref "<<d.ref<<" here -> partner\n";note(o.str().c_str());}
              for(auto it=levelIn.begin();it!=levelIn.end();){
                  if(it->item<100){++it;continue;}
                  mod::structures::MaterialSync::Delivered d{it->ref,uint8_t(it->item-100),int32_t(it->position[0])};auto f=byRef.find(d.ref);
                  if(mod::structures::MaterialSync::wanted(d)&&f!=byRef.end()&&levelApi.give){
                      mod::roads::Set s{};s[d.kind]=d.amount;levelApi.give(f->second->object,s);
                      std::ostringstream o;o<<"STRUCT partner delivered "<<d.amount<<" of material "<<int(d.kind)<<" to ref "<<d.ref<<": counted here\n";note(o.str().c_str());}
                  it=levelIn.erase(it);
              } }
            for(auto& l:levelSync.observe(seen)){tell(l);std::ostringstream o;o<<"STRUCT ref "<<l.ref<<" reached level "<<l.level<<" here -> partner\n";note(o.str().c_str());}
            if(levelTell){levelTell=false;for(auto& l:seen)if(l.level>=2)tell(l);}
            for(auto& e:levelIn)levelWants[e.ref]={e.item,now+60000};
            for(auto it=levelWants.begin();it!=levelWants.end();){
                auto f=byRef.find(it->first);
                if(f==byRef.end()){if(now>it->second.second)it=levelWants.erase(it);else ++it;continue;}   // the copy is still being built
                mod::structures::LevelSync::Level l{it->first,it->second.first};
                if(mod::structures::LevelSync::wanted(f->second->level,l)){
                    levelSync.applied(l);auto did=levelApi.raise(f->second->object,l.level);
                    std::ostringstream o;o<<"STRUCT partner's structure ref "<<l.ref<<" is level "<<l.level<<", here "<<f->second->level<<": "<<did<<"\n";note(o.str().c_str());
                }
                it=levelWants.erase(it);
            }
        }
        levelIn.clear();
        for(auto& b:structSync.observe(records)) {
            ds::CargoEvent e;e.type=3;e.item=mod::structures::pack(b);e.ref=structIdBase+b.id;e.yaw=b.yaw;
            e.position={b.position[0],b.position[2],b.position[1]};   // game -> adapter axes
            core->queueCargo(e);++structSent;
            std::ostringstream o;o<<"STRUCT built type "<<int(b.type)<<" id "<<b.id<<" at "<<b.position[0]<<","<<b.position[1]<<","<<b.position[2]<<" -> partner\n";note(o.str().c_str());
        }
        // The partner dismantled a structure: once our Net copy stands, remove it (Net only, a 3 m box around it).
        for(auto& at:netCopies.due(records,now)) {
            if(!unconstruct)break;
            mod::puppet::Transform t;t.position=at;t.rotation={1,0,0,0,1,0,0,0,1};
            unconstruct({-1.5f,-1.5f,-3,0},{1.5f,1.5f,3,0},t,false,false,true);++structRemoved;
            std::ostringstream o;o<<"STRUCT partner removed at "<<at[0]<<","<<at[1]<<","<<at[2]<<"\n";note(o.str().c_str());
        }
        for(auto& rm:structSync.takeRemoved()) {
            ds::CargoEvent e;e.type=4;e.ref=structIdBase+rm.id;e.item=rm.type;e.position={rm.position[0],rm.position[2],rm.position[1]};   // game -> adapter axes
            core->queueCargo(e);
            note(("STRUCT dismantled id "+std::to_string(rm.id)+" -> partner\n").c_str());
        }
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
        // The partner body and this porter: the mod calls the game on both from its tick.
        repBody.entity=repWatch;repSelf.entity=anchorNow().entity;
        for(auto* w:{&repBody,&repSelf}){w->entryEntity=w->entity;w->entryHead=repQueue(w->entity);if(w->entryHead)++w->waiting;}
    }
    void Runtime::quietBodyInventory(uint64_t body,uint64_t now){quietInventoryOf(body,now,kukanBody,kukanComponent);}
    void Runtime::quietInventoryOf(uint64_t body,uint64_t now,uint64_t& kukanBody,uint64_t& kukanComponent){
        if(!sampler||!body){kukanBody=0;kukanComponent=0;return;}
        uint64_t vtable=0;
        if(body!=kukanBody||!kukanComponent||!sampler->read(kukanComponent,&vtable,8)||vtable!=sampler->base+0x3d7eec8){
            kukanBody=body;kukanComponent=0;int32_t count=0;uint64_t list=0;
            if(!sampler->read(body+0x90,&count,4)||!sampler->read(body+0x98,&list,8)||!list||count<=0||count>512)return;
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
    void Runtime::linkBodyUpdate(uint64_t body,uint64_t player){
        if(!config.bodyUpdateLink||!sampler||!body||!player||(body==linkedBody&&player==linkedPlayer))return;
        linkedBody=body;linkedPlayer=player;
        if(joinUpdateGroup(body,player))note("BODY joined to this porter's update group\n");
    }
    bool Runtime::joinUpdateGroup(uint64_t body,uint64_t player){
#ifdef _WIN32
        static const uint8_t want[16]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57};uint8_t got[16]{};
        if(!sampler->read(sampler->base+0x23f4040,got,16)||std::memcmp(got,want,16)){note("BODY update link unavailable: the link function differs\n");return false;}
        reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint32_t)>(sampler->base+0x23f4040)(player+0x208,body,player,0);
        return true;
#else
        (void)body;(void)player;return false;
#endif
    }
    void Runtime::tickCrowd(const mod::puppet::Anchor& anchor,const mod::puppet::Transform* goal,const ds::Animation* sample,bool fresh,double speed,uint32_t actions,uint64_t now){
        if(!crowdBodies||(!crowdWanted&&!crowdBodies->size()))return;
        uint64_t began=mod::nowUs();
        if(crowdTickAt&&now-crowdTickAt>crowdGapWorstMs)crowdGapWorstMs=now-crowdTickAt;
        crowdTickAt=now;
        // Rings of 6, 12, 18 ... bodies, 2 m apart, at the centre's height (flat ground is assumed). With no centre
        // (no partner shown and no readable porter) they wait hidden.
        std::vector<mod::puppet::Transform> places(crowdWanted);std::vector<mod::others::Want> wants(crowdWanted);
        bool centred=goal||(anchor.entity&&anchor.pose.available);
        mod::puppet::Transform centre;if(goal)centre=*goal;else if(centred)centre=mod::puppet::transform(anchor.pose);
        for(size_t i=0;i<crowdWanted;++i){
            size_t ring=1,first=0;while(i>=first+6*ring){first+=6*ring;++ring;}
            double angle=6.283185307179586*double(i-first)/double(6*ring),radius=2.0*double(ring);
            places[i]=centre;places[i].position[0]+=radius*std::cos(angle);places[i].position[1]+=radius*std::sin(angle);
            wants[i].key=i;if(centred){wants[i].goal=&places[i];wants[i].sample=sample;wants[i].fresh=fresh;wants[i].speed=speed;wants[i].actions=actions;}
        }
        crowdBodies->drive(wants,anchor,now);
        uint64_t took=mod::nowUs()-began;crowdSumUs+=took;++crowdTicks;if(took>crowdWorstUs)crowdWorstUs=took;
        if(now-crowdNotedAt>=5000){crowdNotedAt=now;std::ostringstream o;
            o<<"CROWD wanted "<<crowdWanted<<" made "<<crowdBodies->made()<<" driving "<<crowdBodies->driving()<<" given up "<<crowdBodies->givenUp()<<" tick avg "<<(crowdTicks?crowdSumUs/crowdTicks:0)<<" us worst "<<crowdWorstUs
             <<" us, longest gap between ticks "<<crowdGapWorstMs<<" ms over "<<crowdTicks<<" ticks\n";note(o.str().c_str());
            crowdSumUs=crowdTicks=crowdWorstUs=crowdGapWorstMs=0;}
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
            static const uint8_t want[17]={0x48,0x89,0x5c,0x24,0x18,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x99,0x28,0x02,0x00,0x00};uint8_t got[17]{};
            if(sampler->read(sampler->base+0x237e240,got,17)&&!std::memcmp(got,want,17)){auto f=reinterpret_cast<void(*)(uint64_t)>(sampler->base+0x237e240);repFlush=[f](uint64_t rep){f(rep);};}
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
                auto& e=mod::guard::seen[i];uint64_t base=sampler?sampler->base:0;std::ostringstream o;o<<std::hex<<"GUARD hit "<<i<<": target 0x"<<e.target<<" vtable ";
                if(base&&e.vtable>=base&&e.vtable<base+0x8000000)o<<"ds.exe+0x"<<e.vtable-base;else o<<"0x"<<e.vtable;
                o<<" callers ds.exe+0x"<<(e.caller>base?e.caller-base:0)<<" ds.exe+0x"<<(e.caller2>base?e.caller2-base:0)<<"\n";note(o.str().c_str());
            }
            guardNoted=n;note(("GUARD a deferred call with a bad function was skipped ("+std::to_string(n)+" so far; "+std::to_string(mod::guard::abandoned.load())+" times the rest of that entity's queue was dropped)\n").c_str());}
        unsigned w=mod::guard::walkLeft.load()+mod::guard::abandoned.load();
        if(w!=walkNoted){walkNoted=w;std::ostringstream o;o<<"GUARD a dangling queue of deferred calls was left "<<w<<" times ("<<mod::guard::unwound.load()<<" from deeper frames); entities"<<std::hex;
            for(auto& q:mod::guard::queueEntity)if(uint64_t e=q.load())o<<" 0x"<<e;
            o<<"\n";note(o.str().c_str());}
        unsigned c=mod::guard::cullSkipped.load();
        if(c!=cullNoted&&(c<16||c-cullNoted>=1000||!cullNoted)){
            cullNoted=c;std::ostringstream o;o<<"GUARD the culling job met a drawable that had left the tree: skipped ("<<c<<" so far, "<<mod::guard::cullRepaired.load()<<" mended)";
            uint64_t base=sampler?sampler->base:0;
            for(auto& s:mod::guard::cullSeen)if(uint64_t at=s.object.load())o<<std::hex<<"; object 0x"<<at<<" vtable ds.exe+0x"<<(s.vtable>base?s.vtable-base:0)<<" index 0x"<<s.index<<" flags 0x"<<s.flags<<std::dec<<" x"<<s.hits.load();
            o<<"\n";note(o.str().c_str());}
#endif
    }
    void Runtime::storySend(const std::string& d) {
#ifndef MOD_FAKE_NETWORK
        if(config.group)return;   // no partner (group play): the direct socket does not exist
        sendto(socket,d.data(),int(d.size()),0,reinterpret_cast<sockaddr*>(&peer),sizeof(peer));
#else
        (void)d;
#endif
    }
    void Runtime::storyDatagram(const std::string& d) {
        if(storyHost){auto a=storyServe.answer(d);if(!a.empty()){storySend(a);++storyChunks;}}
        else if(storyFetch)storyFetch->take(d);
    }
    void Runtime::storyPoll(uint64_t now) {
        if(!storyFetch||now<storyPollAt||!core||!core->connected())return;
        storyPollAt=now+20;for(auto& d:storyFetch->poll(16))storySend(d);
    }
    void Runtime::storyTell(const mod::story::News& n){core->queueCargo(mod::story::encode(n));}
    std::string Runtime::storyState(const mod::story::SaveState& s){
        std::ostringstream o;o<<"readable="<<s.readable<<" in_game="<<s.inGame<<" requests="<<s.requests<<" pending_type="<<int(s.pendingType)<<" module_state="<<int(s.module);
        if(storyNewest)o<<" newest="<<storyNewest->folder<<" size="<<storyNewest->size<<" time="<<storyNewest->time;else o<<" newest=none";
        return o.str();
    }
    void Runtime::tickHostFinish(uint64_t now){
        if(!config.group||!sampler||now<finishAt+500)return;
        finishAt=now;
        // One mod-log line per reason, so a feature that stays idle says why without repeating itself.
        auto once=[&](const std::string& key,const std::string& text){if(finishLogged.insert(key).second)note(("STORYFINISH "+text+"\n").c_str());};
        auto put=[&](const std::filesystem::path& file,const std::string& text)->bool{
            auto temp=file;temp+=".tmp";
            try{{std::ofstream f(temp,std::ios::binary|std::ios::trunc);f.exceptions(std::ios::badbit|std::ios::failbit);f<<text;f.flush();}
#ifdef _WIN32
                return MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
                std::filesystem::rename(temp,file);return true;
#endif
            }catch(const std::exception&){return false;}};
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
                    chatLines.emplace_back(mod::debugmenu::wide(text));
                    finishAnnounced=finishOfferSeen;put(storyFolder/"story-finish-announced.json",mod::storyfinish::announcedDocument(*finishSession,finishOfferSeen).dump());
                }
            }catch(const std::exception&){}
            return;
        }
        const auto settings=storyPolicy.settings(config.shareStoryCases,config.groupOrders,config.storyLastCase,config.storyDeliveredCargo,now,config.storyTakeCases,config.storyFinish);
        mod::storyfinish::View v;v.now=now;auto going=worldGoing();auto anchor=anchorNow();
        v.loaded=cache.available&&anchor.entity&&!going.second;
        const auto state=mod::story::readSaveState(*sampler,sampler->base);
        v.active=settings.finish=="host"&&settings.hostFinish&&settings.storySave&&crowd&&crowd->client().online();
        v.saveBusy=!state.readable||state.requests||state.pending;
        const auto u=mod::ui::read(*sampler,sampler->base,v.loaded);
        v.quiet=mod::storyfinish::quiet(state.inGame,cache.gated,inEvent,going.first||going.second,anchor.entity,u);
        v.room=mod::storyfinish::room(state.inGame,cache.gated,inEvent,going.first||going.second,anchor.entity,u);
        if(v.loaded)v.orders=mod::orders::readOrders(*sampler,sampler->base,orderDetails);
        // A missing or ambiguous account folder only stops the capture of a file: completions are still noted.
        if(!finishAccount)try{finishAccount=mod::story::account(storyFolder);}catch(const std::exception& e){once(std::string("account:")+e.what(),std::string("cannot find the save folder, completions are kept but nothing is captured: ")+e.what());}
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
            chatLines.emplace_back(u"Saved; sending to your group.");
        }catch(const std::exception& e){note((std::string("STORYFINISH waiting for the finished save: ")+e.what()+"\n").c_str());}
        if(finishAwait)try{
            if(mod::storyfinish::publishedMatches(json::parseFile(slurp(storyFolder/"story-finish-published.json"),512),finishAwait->covered,finishAwait->hash)){
                chatLines.emplace_back(u"Your group can continue from your save.");finishAwait.reset();}
        }catch(const std::exception&){}
    }
    void Runtime::tickStory(uint64_t now) {
        tickHostFinish(now);
        if(!core||!sampler){storyIn.clear();return;}
        bool on=config.storyResync!="off";
        if((on||config.shareStoryOrders)&&cache.available&&now-storyWatchAt>=1000){
            storyWatchAt=now;
            for(auto& m:storyWatch.observe(mod::orders::readOrders(*sampler,sampler->base,orderDetails))){
                std::ostringstream o;o<<"ORDER story "<<std::hex<<m.now.id<<std::dec<<" (detail "<<int(m.now.detail)<<") state "<<m.was.state<<"->"<<m.now.state<<" result "<<int(m.was.result)<<"->"<<int(m.now.result)<<"\n";note(o.str().c_str());
            }
        }
        // The lab commands below also run without the resync (group play has no partner to resync with) while
        // puppet_probe is on, as the other puppet command files do: only while a command waits or a watch runs.
        if(!on&&!(config.puppetProbe&&(storyWatchUntil||commandWaiting(storyCommand)))){storyIn.clear();return;}
        bool host=config.role=="host";
        if(!storyTried){
            storyTried=true;
            try{storyAccount=mod::story::account(storyFolder);}catch(const std::exception& e){note((std::string("STORY saves unavailable: ")+e.what()+"\n").c_str());}
            try{storySave=mod::story::nativeSave(*sampler);}catch(const std::exception& e){note((std::string("STORY save request unavailable: ")+e.what()+"\n").c_str());}
            try{storyLoad=mod::story::nativeLoad(*sampler);}catch(const std::exception& e){note((std::string("STORY load request unavailable: ")+e.what()+"\n").c_str());}
        }
        if(on&&!storyHost&&!storyGuest){
            bool automatic=config.storyResync=="auto";
            if(host)storyHost=std::make_unique<mod::story::Host>(automatic);else storyGuest=std::make_unique<mod::story::Guest>(automatic);
            note((std::string("STORY resync on: ")+(host?"host":"guest")+", "+config.storyResync+", key "+std::to_string(config.storyKey)+", save "+(storySave?"armed":"off")+", load "+(storyLoad?"armed":"off")+", account "+(storyAccount?std::to_string(storyAccount->id):std::string("unknown"))+"\n").c_str());
        }
        auto state=mod::story::readSaveState(*sampler,sampler->base);
        bool connected=core->connected(),inWorld=cache.available&&!cache.gated&&!inEvent&&state.readable&&state.inGame;
        // Lab commands, each one call alone: "save 1", "load <type*100+slot>" (100: manualsave0), "state 0", "key 1",
        // "watch <seconds>" (the save state twice a second).
        if(commandWaiting(storyCommand)){
            auto text=takeCommand(storyCommand,"story");
            auto stamp=mod::runStamp();
            if(mod::puppet::parseCargoCommand(text,stamp,"state")){if(storyAccount)storyNewest=mod::story::newest(storyAccount->folder);note(("STORY test: state "+storyState(state)+"\n").c_str());}
            else if(auto w=mod::puppet::parseCargoCommand(text,stamp,"watch");w&&*w<=600){storyWatchUntil=now+uint64_t(*w)*1000;storyWatchNext=0;}
            else if(mod::puppet::parseCargoCommand(text,stamp,"key")){storyKeyCommand=true;note("STORY test: catch-up key\n");}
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
        if(!on){storyIn.clear();return;}
        std::vector<mod::story::News> news;
        for(auto& e:storyIn){if(auto n=mod::story::decode(e))news.push_back(*n);else note("STORY refused: malformed news\n");}
        storyIn.clear();
        if(storyHost){
            mod::story::HostIn in;in.now=now;in.connected=connected;in.inWorld=inWorld;in.saveBusy=state.requests||state.pending;in.episode=cache.story.episode;in.completed=storyWatch.completed();
            for(auto& n:news){
                if(n.what==mod::story::Ask)in.asked=true;
                else if(n.what==mod::story::Loaded)note(("STORY the partner loaded generation "+std::to_string(n.generation)+" ("+std::to_string(storyChunks)+" chunks served so far)\n").c_str());
                else if(n.what==mod::story::Failed)note(("STORY the partner could not load generation "+std::to_string(n.generation)+"\n").c_str());
            }
            if(storyAccount&&connected&&now-storyLookAt>=(storyHost->waiting()?500u:mod::activeTimers().storyLookIdleMs)){storyLookAt=now;storyNewest=mod::story::newest(storyAccount->folder);}
            in.newest=storyNewest;
            auto out=storyHost->tick(in);
            for(auto& l:out.log)note((l+"\n").c_str());
            if(out.save){if(storySave)storySave();else note("STORY save request unavailable: nothing asked\n");}
            if(out.offer){storyOfferGeneration=out.generation;storyOfferUntil=now+20000;}
            if(storyOfferGeneration){
                // The checkpoint the game just wrote, and no other: the newest readable one could be an older save.
                // The game can still be writing the file, so the read is tried again for twenty seconds.
                std::optional<launcher::saves::Checkpoint> c;std::string why="the save folder is not known";
                if(storyAccount&&storyNewest)c=launcher::saves::named(storyAccount->folder,storyNewest->folder,&why);
                if(c)storyServe.offer(config.session,storyOfferGeneration,*c);
                if(c&&storyServe.news().what){storyOfferGeneration=0;storyTell(storyServe.news());note(("STORY offering "+c->folder+" to the partner, "+std::to_string(c->bytes.size())+" bytes\n").c_str());}
                else if(now>=storyOfferUntil){
                    storyOfferGeneration=0;storyHost->unreadable();
                    // What was there, for the record: the size and the first bytes (three decimal sizes lead a checkpoint).
                    std::string seen="unknown";
                    if(storyAccount&&storyNewest){std::error_code ec;auto file=storyAccount->folder/storyNewest->folder/"checkpoint.dat";auto size=std::filesystem::file_size(file,ec);
                        std::ifstream f(file,std::ios::binary);char head[24]{};f.read(head,sizeof head);std::ostringstream o;o<<(ec?0:size)<<" bytes, head";
                        for(std::streamsize i=0;i<f.gcount();++i)o<<' '<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(static_cast<unsigned char>(head[i]));seen=o.str();}
                    note(("STORY the checkpoint could not be read ("+(c?std::string("too large or empty"):why)+"; file "+seen+"): nothing offered\n").c_str());}
            }
        }
        if(storyGuest){
            mod::story::GuestIn in;in.now=now;in.connected=connected;in.inWorld=inWorld;in.porter=cache.available;in.saveBusy=state.requests||state.pending;in.news=news;
            in.key=storyEdge.pressed(connected&&config.storyKey&&modKey(config.storyKey),now)||storyKeyCommand;storyKeyCommand=false;
            in.fetched=storyFetch&&storyFetch->done();
            if(storyFetch&&!in.fetched){int p=storyFetch->percent()/25*25;if(p!=storyPercent){storyPercent=p;note(("STORY fetch "+std::to_string(p)+"%\n").c_str());}}
            auto out=storyGuest->tick(in);
            for(auto& l:out.log)note((l+"\n").c_str());
            if(out.ask)storyTell({mod::story::Ask,1,0,0});
            if(out.fetch){storyFetch=std::make_unique<mod::story::Fetch>(config.session,*out.fetch);storyPercent=-1;storyPollAt=0;}
            if(out.notice&&notices)notices->event(mod::notice::Kind::StoryOffer,partnerName,now);
            if(out.install){
                bool ok=false;
                try{if(!storyAccount||!storyFetch)throw std::runtime_error("no account folder");mod::story::install(*storyAccount,storyFetch->bytes());ok=true;note("STORY the partner's checkpoint is in place as manualsave0 (re-signed for this account)\n");}
                catch(const std::exception& e){note((std::string("STORY install failed: ")+e.what()+"\n").c_str());}
                storyGuest->installed(ok);
                if(!ok){storyFetch.reset();if(notices)notices->event(mod::notice::Kind::StoryFailed,partnerName,now);}
            }
            if(out.load){
                int r=storyLoad?storyLoad(mod::story::LoadType,mod::story::LoadSlot):-1;
                note(("STORY load request result "+std::to_string(r)+" (2 asked, 1 the game does not list the save, 0 not asked, -1 unavailable); "+storyState(mod::story::readSaveState(*sampler,sampler->base))+"\n").c_str());
                if(r!=2){auto refused=storyGuest->refused(now);if(refused.tell)out.tell=refused.tell;note("STORY load refused\n");}
            }
            if(out.tell){
                if(connected)storyTell(*out.tell);
                storyFetch.reset();
                if(out.tell->what==mod::story::Loaded){
                    // A new world: what the order sync knew is the old one's. It learns again; nothing of the load is told as news.
                    orderSync.reset();unitSync=mod::orders::UnitSync();storyWatch.reset();
                    if(notices)notices->event(mod::notice::Kind::StoryLoaded,partnerName,now);
                }
                else if(notices)notices->event(mod::notice::Kind::StoryFailed,partnerName,now);
            }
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
    void Runtime::tickOrders(uint64_t now) {
        if(!core||!sampler||!config.shareOrders){orderIn.clear();return;}
        if(!orderTried){orderTried=true;try{orderRequest=mod::orders::nativeRequest(*sampler);}catch(const std::exception& e){note((std::string("ORDER unavailable: ")+e.what()+"\n").c_str());}}
        bool linked=core->connected()&&partnerMode();
        // Story orders travel one way: the host tells, the guest takes (share_story_orders).
        orderSync.scope.storyOut=config.shareStoryOrders&&config.role=="host";
        orderSync.scope.storyIn=config.shareStoryOrders&&(config.role=="guest"||config.role=="client");
        if(!linked&&orderLinked)orderSync.reset();   // the next partner is told what is under way
        orderLinked=linked;
        if(!orderRequest||!linked){orderIn.clear();return;}
        if(orderIn.empty()&&now-orderReadAt<mod::activeTimers().orderReadMs)return;
        orderReadAt=now;
        auto orders=mod::orders::readOrders(*sampler,sampler->base,orderDetails);if(orders.empty())return;
        static const char* names[]={"","start","success","fail"};
        std::vector<mod::orders::Unit> units;if(config.shareOrderUnits)units=mod::orders::readUnits(*sampler,sampler->base);
        for(auto& e:orderIn){
            if((e.item&0xffff)>=mod::orders::UnitBase&&(e.item&0xffff)<mod::orders::UnitBase+64){
                // The partner handed a unit in: it is delivered here too, and this game's copy of that cargo goes.
                uint8_t n=uint8_t((e.item&0xffff)-mod::orders::UnitBase);
                if(!config.shareOrderUnits)continue;
                bool mine=false;for(auto& o:orders)if(o.id==e.ref)mine=mod::orders::takes(orderSync.scope,o);
                if(!mine){std::ostringstream o;o<<"ORDER partner handed in unit "<<int(n)<<" of "<<std::hex<<e.ref<<std::dec<<": not an order taken from the partner here\n";note(o.str().c_str());continue;}
                auto* u=unitSync.wanted(units,e.ref,n);
                std::ostringstream o;o<<"ORDER partner handed in unit "<<int(n)<<" of "<<std::hex<<e.ref<<std::dec;
                if(!u){o<<": not waiting here\n";note(o.str().c_str());continue;}
                unitSync.applied(e.ref,n);
                const uint32_t packed=(uint32_t(e.position[0])&0xffff)|((e.item>>16)<<16);
                const unsigned removed=deliverUnitHere(*u,packed,float(e.position[1]),float(e.position[2]));
                o<<": marked delivered, "<<removed<<" cargo record(s) removed\n";note(o.str().c_str());continue;
            }
            mod::orders::Change c{e.ref,uint8_t(e.item)};if(c.what<1||c.what>3)continue;
            if(!orderSync.wanted(orders,c)){std::ostringstream o;o<<"ORDER partner's "<<names[c.what]<<" of "<<std::hex<<c.id<<std::dec<<" does not apply here";
                for(auto& x:orders)if(x.id==c.id)o<<" (detail "<<int(x.detail)<<", state "<<x.state<<", result "<<int(x.result)<<")";   // a story order that does not fit: the two stories differ
                o<<"\n";note(o.str().c_str());continue;}
            bool ok=orderRequest(c.id,c.what);if(ok){orderSync.applied(c);++orderApplied;}
            if(ok&&config.shareOrderLoad){if(c.what==mod::orders::Start)orderLoads.started(c.id,true,now);else orderLoads.ended(c.id);}
            std::ostringstream o;o<<"ORDER partner: "<<names[c.what]<<" of "<<std::hex<<c.id<<std::dec<<(ok?" requested":" refused by the game")<<"\n";note(o.str().c_str());
        }
        if(!orderIn.empty()){orderIn.clear();return;}   // the game runs the requests on its next update: look again then
        std::vector<uint64_t> under;for(auto& o:orders)if(mod::orders::shareable(o)&&o.state==mod::orders::Progress)under.push_back(o.id);
        if(config.shareOrderLoad){cargoSync.shareMissions(under);orderLoads.underWay(under,now);}   // their cases are shared cargo that stays order cargo (tickCargo)
        if(config.shareOrderUnits){
            std::vector<uint64_t> underSent;for(auto& o:orders)if(mod::orders::sends(orderSync.scope,o)&&o.state==mod::orders::Progress)underSent.push_back(o.id);
            for(auto& u:unitSync.observe(units,underSent)){
                ds::CargoEvent e;e.type=mod::orders::WireType;e.item=uint32_t(mod::orders::UnitBase+u.unit);e.ref=u.mission;
                // The wire keeps positions within 100 km: the packed word travels as its low half there and its high
                // half in the item's upper bits; the two condition values are small numbers (a float is exact in a double).
                e.item|=(u.packed>>16)<<16;
                auto fits=[](float v){return std::isfinite(v)&&std::fabs(v)<=100000.f?double(v):0.0;};
                e.position={double(u.packed&0xffff),fits(u.life[0]),fits(u.life[1])};
                core->queueCargo(e);++orderSent;
                std::ostringstream o;o<<"ORDER unit "<<int(u.unit)<<" of "<<std::hex<<u.mission<<std::dec<<" handed in here -> partner\n";note(o.str().c_str());
            }
        }
        for(auto& c:orderSync.observe(orders)){
            ds::CargoEvent e;e.type=mod::orders::WireType;e.item=c.what;e.ref=c.id;core->queueCargo(e);++orderSent;
            if(config.shareOrderLoad&&c.what!=mod::orders::Start)orderLoads.ended(c.id);
            std::ostringstream o;o<<"ORDER "<<names[c.what]<<" of "<<std::hex<<c.id<<std::dec<<" here -> partner\n";note(o.str().c_str());
        }
    }
    std::string Runtime::rewardLine(const mod::rewards::Facility& f){
        std::ostringstream o;o<<"facility "<<std::hex<<f.hash<<std::dec<<" points "<<f.points<<" level "<<f.level<<" (floor "<<f.floor<<", cap "<<f.cap<<")";return o.str();
    }
    std::string Runtime::rewardCap(const mod::rewards::Facility& f,int32_t points){
        std::ostringstream o;o<<"level cap ";if(f.highest==mod::rewards::Unknown)o<<"unknown";else o<<f.highest;
        o<<", points alone give level "<<mod::rewards::levelOf(f,points,mod::rewards::MaxLevel);return o.str();
    }
    std::string Runtime::rewardCapNow(const mod::rewards::Facility& f,int32_t points) const {
        std::vector<mod::rewards::Facility> one{f};mod::rewards::readHighest(*sampler,sampler->base,one);return rewardCap(one[0],points);
    }
    void Runtime::tickRewards(uint64_t now) {
        if(!core||!sampler||!config.shareRewards){rewardIn.clear();return;}
        if(!rewardTried){
            rewardTried=true;try{rewardApi=mod::rewards::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("REWARD add unavailable: ")+e.what()+"\n").c_str());}
            note((std::string("REWARD sharing on: add ")+(rewardApi.add?"armed":"off (read and log only)")+"\n").c_str());
        }
        // Another world (a save loaded): every total jumps; learn them again once it has settled.
        auto anchor=anchorNow();
        if(anchor.entity!=rewardPorter){rewardPorter=anchor.entity;rewardSync.forget();rewardPending.clear();rewardSettled=now+mod::activeTimers().rewardSettleMs;}
        bool linked=core->connected()&&partnerMode();
        if(linked!=rewardLinked){rewardSync.unlinked();rewardPending.clear();}
        rewardLinked=linked;
        for(auto& e:rewardIn){
            auto n=mod::rewards::decode(e);
            if(!n){note("REWARD refused: malformed news\n");continue;}
            if(!linked)continue;
            auto& p=rewardPending[n->hash];if(n->points>p.points)p=*n;     // the highest total heard counts
        }
        rewardIn.clear();
        if(!rewardPorter||now<rewardSettled||now-rewardReadAt<mod::activeTimers().rewardReadMs)return;
        rewardReadAt=now;
        auto facilities=mod::rewards::readFacilities(*sampler,sampler->base);if(facilities.empty())return;
        // First what rose here (so a delivery here is never mistaken for a top-up), then the partner's totals.
        for(auto& n:rewardSync.observe(facilities)){
            if(!linked)continue;
            core->queueCargo(mod::rewards::encode(n));++rewardSent;
            std::ostringstream o;o<<"REWARD facility "<<std::hex<<n.hash<<std::dec<<" rose here to "<<n.points<<" points (level "<<n.level<<") -> partner\n";note(o.str().c_str());
        }
        if(rewardPending.empty()||inEvent||!cache.available)return;       // a top-up waits for the porter to be in the world
        for(auto& [hash,n]:rewardPending){
            rewardSync.heard(n);
            const mod::rewards::Facility* local=nullptr;for(auto& f:facilities)if(f.hash==hash)local=&f;
            std::ostringstream o;o<<"REWARD partner's facility "<<std::hex<<hash<<std::dec<<" is at "<<n.points<<" points (level "<<n.level<<"): ";
            if(!local){o<<"unknown here\n";note(o.str().c_str());continue;}
            int32_t owed=mod::rewards::Sync::owed(*local,n);
            if(owed<=0){o<<"nothing to add (here "<<local->points<<", level "<<local->level<<")\n";note(o.str().c_str());continue;}
            if(!rewardApi.add){o<<owed<<" short here, not added (add unavailable)\n";note(o.str().c_str());continue;}
            bool ok=rewardApi.add(local->resource,owed);
            int32_t after[2]{local->points,local->level};sampler->read(local->record+8,after,8);
            if(ok)++rewardApplied;
            o<<owed<<(ok?" added here":" refused by the game")<<", "<<local->points<<" -> "<<after[0]<<" points, level "<<local->level<<" -> "<<after[1];
            if(after[1]<n.level)o<<" ("<<rewardCapNow(*local,after[0])<<")";     // behind the partner's level: say what the game holds it to
            o<<"\n";note(o.str().c_str());
        }
        rewardPending.clear();
    }
    void Runtime::tickRoads(uint64_t now) {
        if(!core||!sampler||!config.shareRoads){roadIn.clear();return;}
        if(!roadTried){roadTried=true;try{roadApi=mod::roads::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("ROAD unavailable: ")+e.what()+"\n").c_str());}}
        // Another world (a save loaded): the pavers' numbers jump; learn them again once it has settled.
        auto anchor=anchorNow();
        if(anchor.entity!=roadPorter){roadPorter=anchor.entity;roadSync.forget();roadSettled=now+mod::activeTimers().roadSettleMs;roadTell=true;}
        bool linked=core->connected()&&partnerMode();if(linked&&!roadLinked)roadTell=true;
        roadLinked=linked;
        if(!roadApi.give||!roadPorter||now<roadSettled||now-roadReadAt<mod::activeTimers().roadReadMs)return;
        roadReadAt=now;
        auto pavers=mod::roads::readPavers(*sampler,sampler->base);
        // On joining (and after a save was loaded) each side tells the other all its pavers hold: both worlds get
        // the roads of either.
        if(roadTell&&linked&&!pavers.empty()){
            roadTell=false;auto all=mod::roads::Sync::everything(pavers);
            for(auto& n:all){ds::CargoEvent e;e.type=mod::roads::WireType;e.item=n.item;e.ref=n.id;e.position={double(n.amount),0,0};core->queueCargo(e);++roadSent;}
            std::ostringstream o;o<<"ROAD this world's pavers -> partner ("<<all.size()<<" entries)\n";note(o.str().c_str());
        }
        // First what this game saw (so a delivery here is never mistaken for the partner's), then the partner's news.
        for(auto& n:roadSync.observe(pavers)){
            if(!core->connected()||!partnerMode())continue;
            ds::CargoEvent e;e.type=mod::roads::WireType;e.item=n.item;e.ref=n.id;e.position={double(n.amount),0,0};core->queueCargo(e);++roadSent;
            std::ostringstream o;if(n.item==mod::roads::Built)o<<"ROAD built at paver "<<n.id<<" here -> partner\n";else o<<"ROAD "<<n.amount<<" of material "<<n.item-mod::roads::Material<<" delivered to paver "<<n.id<<" here -> partner\n";
            note(o.str().c_str());
        }
        for(auto& e:roadIn){
            mod::roads::News n{uint32_t(e.ref),e.item,int32_t(e.position[0])};
            auto* p=mod::roads::Sync::wanted(pavers,n);if(!p)continue;
            std::ostringstream o;
            if(n.item==mod::roads::Built){roadSync.applied(n.id);roadApi.complete(p->address);o<<"ROAD partner's road at paver "<<n.id<<" is built: completed here\n";}
            else if(n.item>=mod::roads::Total){
                // Read again: an earlier entry of the same batch may have changed this paver.
                mod::roads::Paver fresh=*p;if(!sampler->read(p->address+0x210,fresh.own.data(),sizeof fresh.own)||!sampler->read(p->address+0x248,fresh.net.data(),sizeof fresh.net))continue;
                int32_t owed=mod::roads::Sync::owed(fresh,n);if(owed<=0)continue;
                mod::roads::Set s{};s[n.item-mod::roads::Total]=owed;roadSync.applied(n.id);roadApi.give(p->address,s);
                o<<"ROAD partner's paver "<<n.id<<" holds "<<n.amount<<" of material "<<n.item-mod::roads::Total<<": "<<owed<<" added here\n";
            }
            else{mod::roads::Set s{};s[n.item-mod::roads::Material]=n.amount;if(p->level<2)roadSync.applied(n.id);roadApi.give(p->address,s);
                o<<"ROAD partner delivered "<<n.amount<<" of material "<<n.item-mod::roads::Material<<" to paver "<<n.id<<": counted here\n";}
            ++roadApplied;note(o.str().c_str());
        }
        roadIn.clear();
    }
    void Runtime::tickVoidouts(uint64_t now){
        if(!core||!sampler||!config.shareEnemies){voidIn.clear();return;}
        if(!voidTried){voidTried=true;try{voidAdd=mod::voidout::nativeAdd(*sampler,[this](const std::string& row){note(row.c_str());});}catch(const std::exception& e){note((std::string("VOIDOUT unavailable: ")+e.what()+"\n").c_str());}}
        if(!voidAdd||(voidIn.empty()&&now-voidReadAt<mod::activeTimers().voidReadMs))return;
        voidReadAt=now;
        auto anchor=anchorNow();if(anchor.entity!=voidPorter){voidPorter=anchor.entity;voidSync.forget();}
        auto table=mod::voidout::read(*sampler,sampler->base);
        for(auto& k:voidSync.observe(table)){
            if(!core->connected()||!partnerMode())continue;
            core->queueCargo(mod::voidout::encode(k));
            std::ostringstream o;o<<"VOIDOUT a crater appeared here (radius "<<k.radius<<" m) -> partner\n";note(o.str().c_str());
        }
        for(auto& e:voidIn){
            auto k=mod::voidout::decode(e);if(!k)continue;
            if(!mod::voidout::Sync::wanted(table,*k)){note("VOIDOUT the partner's crater is here already\n");continue;}
            if(auto id=voidAdd(*k)){voidSync.applied(id);std::ostringstream o;o<<"VOIDOUT the partner's crater added here (radius "<<k->radius<<" m)\n";note(o.str().c_str());}
            else note("VOIDOUT the partner's crater was refused (no crater resource yet)\n");
        }
        voidIn.clear();
    }
    void Runtime::tickBts(uint64_t now) {
        if(!core||!sampler||!config.shareEnemies){btIn.clear();return;}
        if(!btTried){btTried=true;try{btDestroy=mod::bts::nativeDestroy(*sampler);btHurt=mod::bts::nativeHurt(*sampler);btCatcher=mod::bts::nativeCatcher(*sampler);}catch(const std::exception& e){note((std::string("BT unavailable: ")+e.what()+"\n").c_str());}}
        if(!btDestroy||!btCatcher||(btIn.empty()&&now-btReadAt<500))return;
        btReadAt=now;
        auto anchor=anchorNow();std::array<double,3> at{};bool here=anchor.entity&&anchor.pose.available;
        if(here){auto p=mod::puppet::transform(anchor.pose).position;at={double(p[0]),double(p[1]),double(p[2])};}
        auto gazers=mod::bts::readGazers(*sampler,sampler->base);auto fights=mod::bts::readFights(*sampler,sampler->base);
        bool send=core->connected()&&partnerMode();
        bool visiting=fightVisiting();   // the catcher fight here is a visited one (fights.h): not this world's to share
        // One health bar for the two games' catchers: first what this game's lost since the last look goes out, then
        // what the partner's lost is taken off here.
        auto catchers=fights.active>0?mod::bts::readCatchers(*sampler,sampler->base):std::vector<mod::bts::Catcher>{};
        for(auto& h:healthSync.observe(catchers)){
            if(!send||visiting)continue;
            ds::CargoEvent e;e.type=mod::bts::WireType;e.item=mod::bts::CatcherHurt;e.ref=h.ordinal;e.position={double(h.percent),0,0};core->queueCargo(e);++btSent;
            std::ostringstream o;o<<"BT catcher "<<h.ordinal<<" lost "<<h.percent<<" % here -> partner\n";note(o.str().c_str());
        }
        for(auto& e:btIn){
            if(visiting&&e.item!=mod::bts::GazerDead)continue;
            if(e.item==mod::bts::CatcherHurt){
                mod::bts::HealthSync::Hurt h{uint32_t(e.ref),float(e.position[0])};
                if(auto next=healthSync.applied(catchers,h)){btHurt(catchers[h.ordinal],*next);catchers[h.ordinal].percent=*next;++btApplied;
                    std::ostringstream o;o<<"BT partner took "<<h.percent<<" % off catcher "<<h.ordinal<<": now "<<*next<<" % here\n";note(o.str().c_str());}
                continue;
            }
            if(e.item==mod::bts::GazerDead){
                if(auto* g=mod::bts::GazerSync::wanted(gazers,e.ref)){gazerSync.applied(e.ref);btDestroy(g->address);++btApplied;std::ostringstream o;o<<"BT partner destroyed a gazer: gone here too (lod "<<g->lod<<")\n";note(o.str().c_str());}
                continue;
            }
            double d=1e9;if(here)d=std::sqrt((at[0]-e.position[0])*(at[0]-e.position[0])+(at[1]-e.position[1])*(at[1]-e.position[1]));
            if(!mod::bts::FightSync::wanted(fights,e.item,d))continue;
            // Not into a new fight while this porter is down or just lost one here (bts.h FightSync::resting).
            if(e.item==mod::bts::FightOn&&(vitalsSeen.dead||fightSync.resting(now))){
                if(!btQuietTold){btQuietTold=true;note("BT partner's fight not started here: this porter is down or just lost a fight\n");}continue;}
            btCatcher(e.item==mod::bts::FightOn?0:1);++btApplied;
            note(e.item==mod::bts::FightOn?"BT partner is in a catcher fight: it starts here too\n":"BT partner's catcher fight is over, area cleared: ended here too\n");
        }
        if(!btIn.empty()){btIn.clear();return;}                          // look again next time, after the game acted
        // On joining (and after a load, once it has settled): the gazers destroyed in this world go to the partner.
        if(anchor.entity!=btPorter){btPorter=anchor.entity;btSettled=now+mod::activeTimers().btSettleMs;btTell=true;}
        if(send&&!btLinked)btTell=true;
        btLinked=send;
        if(btTell&&send&&btPorter&&now>=btSettled){
            btTell=false;auto all=mod::bts::GazerSync::everything(gazers);
            for(auto k:all){ds::CargoEvent e;e.type=mod::bts::WireType;e.item=mod::bts::GazerDead;e.ref=k;core->queueCargo(e);++btSent;}
            if(!all.empty()){std::ostringstream o;o<<"BT "<<all.size()<<" gazers are destroyed in this world -> partner\n";note(o.str().c_str());}
        }
        for(auto k:gazerSync.observe(gazers)){
            if(!send)continue;
            ds::CargoEvent e;e.type=mod::bts::WireType;e.item=mod::bts::GazerDead;e.ref=k;core->queueCargo(e);++btSent;note("BT a gazer was destroyed here -> partner\n");
        }
        if(!fightSync.resting(now))btQuietTold=false;
        for(auto w:fightSync.observe(fights,now)){
            if(!send||!here||visiting)continue;
            ds::CargoEvent e;e.type=mod::bts::WireType;e.item=w;e.position=at;core->queueCargo(e);++btSent;
            note(w==mod::bts::FightOn?"BT a catcher fight runs here -> partner\n":"BT a catcher fight ended here with the area cleared -> partner\n");
        }
    }
    bool Runtime::fightVisiting() const {return fights&&(fights->role()==mod::fights::Role::Visitor||fights->shown());}
    void Runtime::tickFights(uint64_t now){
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
            try{api.command=mod::bts::nativeCatcher(*sampler);api.hurt=mod::bts::nativeHurt(*sampler);api.destroy=mod::bts::nativeDestroy(*sampler);}
            catch(const std::exception& e){if(!fightsTold){fightsTold=true;note((std::string("FIGHT unavailable: ")+e.what()+"\n").c_str());}return;}
            // A shown copy sent back: the catcher command 1, and the cleared sphere it adds taken out again by the
            // keep-clear window of catcherat_end 101 (tickSpawners), so the visitor's world keeps no cleared area.
            api.sendBack=[this,command=api.command]{
                auto before=mod::spawners::clearedSpheres(*sampler,sampler->base);
                command(1);spawnMade.keep.arm(std::move(before),spawnLook(),mod::nowMs());
                note(("SPAWN the fight shown for a visit is sent back (catcher command 1); new cleared spheres are taken out for "+std::to_string(mod::spawners::KeepClearMs/1000)+" s\n").c_str());};
#endif
            mod::fights::Settings s;s.host=config.hostFights;s.join=config.joinFights;s.handoff=config.fightHandoff;
#ifdef MOD_MUTANT_FIGHT_SETTINGS
            s.host=s.join=true;
#endif
            fights=std::make_unique<mod::fights::Fights>(s,std::move(api),[this](const std::string& row){note(row.c_str());});
            note((std::string("FIGHT ready:")+(s.host?" hosts fights":"")+(s.join?" joins fights":"")+"\n").c_str());}
        if(now<fightsReadAt+200)return;
        fightsReadAt=now;
        std::array<double,3> at{cache.local.position[0],cache.local.position[1],cache.local.position[2]};bool available=cache.available&&!cache.gated;
#ifdef MOD_FAKE_NETWORK
        auto l=fakeBts.local(at,available);l.area=gameArea;
#else
        mod::fights::Local l;l.fights=mod::bts::readFights(*sampler,sampler->base);l.at=at;l.area=gameArea;l.available=available;l.dead=vitalsSeen.dead;l.caught=vitalsSeen.caught;
        {auto u=mod::ui::read(*sampler,sampler->base,cache.available);l.boss=(u.flagsKnown&&(u.flags&(uint64_t(1)<<15)))||replayRunning;}   // BossBattle (ui.h), or a boss replay (fact 12)
        if(l.fights.active>0)l.catchers=mod::bts::readCatchers(*sampler,sampler->base);
        if(fights->role()!=mod::fights::Role::None)l.gazers=mod::bts::readGazers(*sampler,sampler->base);
#endif
#ifndef MOD_MUTANT_ARENA_TRAP_OFFERED
        if(arenaAnyFight())l.boss=true;   // a titan or whale trap's fight: never offered, never a visit (jobrunner.h)
#endif
        fights->tick(l,crowd->client(),now);
    }
    void Runtime::tickStoryBoss(uint64_t now){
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
            }catch(const std::exception& e){if(!storyBossTold){storyBossTold=true;note((std::string("STORYBOSS unavailable: ")+e.what()+"\n").c_str());}return;}
#endif
            mod::storyboss::Settings settings;settings.replays=config.groupBossReplays;
            settings.higgs=config.groupBossHiggs;settings.cliff=config.groupBossCliff;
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
#endif
        const auto refusedBefore=storyBoss->counters().refusedUnknown;
        storyBoss->tick(l,crowd->client(),now);
#ifndef MOD_FAKE_NETWORK
        // The actor units once per refused BossBattle, when it is refused (not while a fight is still starting).
        if(storyBoss->counters().refusedUnknown!=refusedBefore&&!storyBossUnitsDumped){
            storyBossUnitsDumped=true;
            auto units=mod::storyboss::actorUnitsSummary(*sampler,sampler->base);
            if(!units.empty())note(("STORYBOSS actor units during refused BossBattle (vtable:actors):"+units+"\n").c_str());
        }else if(!l.inBoss)storyBossUnitsDumped=false;
#endif
        for(auto& line:storyBoss->takeNotices()){
            storyBossLines.push_back(wide(line));
            if(storyBossLines.size()>8)storyBossLines.erase(storyBossLines.begin());
        }
    }
    void Runtime::tickEnemies(uint64_t now) {
        if(!core||!sampler||!config.shareEnemies){enemyIn.clear();return;}
        if(!enemyTried){try{campAlert=mod::enemies::nativeAlert(*sampler);}catch(const std::exception& e){note((std::string("ENEMY camp alert call unavailable: ")+e.what()+"\n").c_str());}}
        if(!enemyTried){enemyTried=true;try{enemyDefeat=mod::enemies::nativeDefeat(*sampler);}catch(const std::exception& e){note((std::string("ENEMY unavailable: ")+e.what()+"\n").c_str());}}
        if(!enemyDefeat||(enemyIn.empty()&&now-enemyReadAt<500))return;
        enemyReadAt=now;
        auto t0=mod::nowUs();auto mules=mod::enemies::readMules(*sampler,sampler->base);
        if(!enemyTimed&&!mules.empty()){enemyTimed=true;std::ostringstream o;o<<"ENEMY "<<mules.size()<<" MULEs read in "<<(mod::nowUs()-t0)/1000.<<" ms\n";note(o.str().c_str());}
        if(mules.empty())return;
        auto camps=campAlert?mod::enemies::readCamps(*sampler,sampler->base):std::vector<mod::enemies::Camp>{};
        for(auto& e:enemyIn){
            if(e.item==mod::enemies::CampAlert){
                if(auto* c=campSync.wanted(camps,e.ref)){campSync.applied(e.ref);campAlert(c->uuid);++enemyApplied;note("ENEMY partner's camp alarm: this game's camp is put on alert\n");}
                continue;
            }
            mod::enemies::Down d{e.ref,uint8_t(e.item)};
            if(auto* m=enemySync.wanted(mules,d)){
                enemySync.applied(d.key);enemyDefeat(m->address,d.kind);++enemyApplied;
                if(d.kind!=mod::enemies::Fainted&&d.kind!=mod::enemies::Dead)enemyRetry[d.key]=now;   // see below
                std::ostringstream o;o<<"ENEMY partner put a MULE down: id "<<std::hex<<m->id<<std::dec<<" kind "<<int(d.kind)<<" lod "<<m->lod<<"\n";note(o.str().c_str());
            }
        }
        if(!enemyIn.empty()){enemyIn.clear();mules=mod::enemies::readMules(*sampler,sampler->base);}
        // The game does not always take a knock-out or a sleep from outside (live: an alerted MULE ignored "asleep");
        // a MULE the partner reported down that still stands a second later is made to faint, which the game takes.
        for(auto it=enemyRetry.begin();it!=enemyRetry.end();){
            if(now-it->second<1000){++it;continue;}
            for(auto& m:mules)if(mod::enemies::key(m.uuid)==it->first&&mod::enemies::condition(m.state,m.flags)==mod::enemies::Up&&m.state!=5){
                enemyDefeat(m.address,mod::enemies::Fainted);note("ENEMY the partner's MULE still stood here: made to faint instead\n");}
            it=enemyRetry.erase(it);
        }
        // On joining (and after a load, once it has settled): the MULEs that are down here go to the partner.
        { auto anchor=anchorNow();bool linked=core->connected()&&partnerMode();
          if(anchor.entity!=enemyPorter){enemyPorter=anchor.entity;enemySettled=now+mod::activeTimers().enemySettleMs;enemyTell=true;}
          if(linked&&!enemyLinked)enemyTell=true;
          enemyLinked=linked;
          if(enemyTell&&linked&&enemyPorter&&now>=enemySettled){
              enemyTell=false;auto all=mod::enemies::Sync::everything(mules);
              for(auto& d:all){ds::CargoEvent e;e.type=mod::enemies::WireType;e.item=d.kind;e.ref=d.key;core->queueCargo(e);++enemySent;}
              if(!all.empty()){std::ostringstream o;o<<"ENEMY "<<all.size()<<" MULEs are down in this world -> partner\n";note(o.str().c_str());}
          } }
        for(auto k:campSync.observe(camps)){
            if(!core->connected()||!partnerMode())continue;
            ds::CargoEvent e;e.type=mod::enemies::WireType;e.item=mod::enemies::CampAlert;e.ref=k;core->queueCargo(e);++enemySent;
            note("ENEMY a camp went on alert here -> partner\n");
        }
        for(auto& d:enemySync.observe(mules)){
            if(!core->connected()||!partnerMode())continue;
            ds::CargoEvent e;e.type=mod::enemies::WireType;e.item=d.kind;e.ref=d.key;core->queueCargo(e);++enemySent;
            std::ostringstream o;o<<"ENEMY a MULE went down here: kind "<<int(d.kind)<<" -> partner\n";note(o.str().c_str());
        }
    }
    std::filesystem::path Runtime::roadLedgerPath() const {
        uint64_t h=1469598103934665603ull;for(unsigned char c:config.onlineServer){h^=c;h*=1099511628211ull;}
        std::ostringstream n;n<<"roads-given-"<<std::hex<<h<<".txt";return modFolder.empty()?std::filesystem::path():modFolder/n.str();}
    void Runtime::tickGroupRoads(uint64_t now){
        if(!config.groupRoads||!sampler||now<groupRoadAt+mod::activeTimers().groupRoadsStepMs)return;
        groupRoadAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        if(!roadTried){roadTried=true;try{roadApi=mod::roads::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("ROAD unavailable: ")+e.what()+"\n").c_str());}}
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
        uint64_t h=1469598103934665603ull;for(unsigned char c:config.onlineServer){h^=c;h*=1099511628211ull;}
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
            catch(const std::exception& e){note((std::string("SUPPLY unavailable: ")+e.what()+"\n").c_str());}}
        if(!supplyApi)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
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
            catch(const std::exception& e){note((std::string("WEAR unavailable: ")+e.what()+"\n").c_str());}}
        if(!wearApi)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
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
            const std::string target=at->base+"/coop/footpaths",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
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
            if(!footpathCodeGood)note(("FOOTPATH unavailable: "+why+"\n").c_str());}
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
        if(!levelTried){levelTried=true;try{levelApi=mod::roads::nativeLevels(*sampler);}catch(const std::exception& e){note((std::string("LEVEL unavailable: ")+e.what()+"\n").c_str());}}
        if(!levelApi.raise)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
        auto all=mod::own_strand::readStructures(*sampler,sampler->base,imageSize);
        std::map<int64_t,const mod::own_strand::Structure*> byKey;for(auto& s:all)if(!s.online.empty()){
            if(config.groupZiplines&&s.record.type>=mod::ziplines::FirstType&&s.record.type<=mod::ziplines::LastType)continue;
            byKey[mod::groupevents::levelKey(s.online)]=&s;}
        for(auto& a:reads)for(auto& e:a.events){
            if(e.kind!="level")continue;
            auto f=byKey.find(e.key);if(f==byKey.end()||int64_t(f->second->record.level)>=e.value)continue;
            auto done=levelApi.raise(f->second->record.object,uint32_t(e.value));levelApplied[e.key]=uint32_t(e.value);levelSeen[e.key]=uint32_t(e.value);
            note(("LEVEL another player raised "+f->second->online+" to level "+std::to_string(e.value)+": "+done+"\n").c_str());}
        for(auto& [k,s]:byKey){
            const uint32_t lv=s->record.level;auto it=levelSeen.find(k);
            if(it==levelSeen.end()){levelSeen[k]=lv;continue;}
            if(lv>it->second){it->second=lv;
#ifndef MUTANT_LEVEL_ECHO
                if(levelApplied.count(k)&&levelApplied[k]>=lv)continue;
#endif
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
        if(!rainTried){rainTried=true;try{rainApi=mod::weather::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("RAIN unavailable: ")+e.what()+"\n").c_str());}}
        if(rainApi)for(auto& p:groupRain.apply(now,here))if(rainApi->influence(mod::weather::Mode::Rain,p.at,mod::groupweather::Radius,mod::groupweather::Lifetime,1+unsigned(p.slot)))++rainPlaced;
#endif
        if(now>=rainNotedAt+30000&&(rainSaid||rainPlaced)){rainNotedAt=now;std::ostringstream x;
            x<<"RAIN said for this porter's ground "<<rainSaid<<" times, others' rain placed here "<<rainPlaced<<" times; the map here "<<(c?std::to_string(*c):std::string("unread"))<<"\n";note(x.str().c_str());}
    }

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
