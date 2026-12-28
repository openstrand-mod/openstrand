// The editor's free camera, research probe (flycam.h). Lab only: puppet_probe and the command file puppet.flycam.
#include "runtime.h"
#include "runtime_headers.h"
#include "assets.h"
#include "buildkinds.h"
#include "scenejob.h"
#include "forceart.h"
#include "signart.h"
#include "../common/tongue.h"
#include "../common/utf8.h"
#include "cargokinds.h"
#include "vehiclekinds.h"
#include "skykinds.h"
#include "weather.h"
#include "own_strand.h"
#include "mule_goal.h"
#include "serverworld.h"
#include "groupsignals.h"
#include "scene.h"
#include "testmode.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
bool flycamAllowed(Runtime& r){return r.inWorldNow()&&!(r.cache.local.flags&(ds::PrivateRoom|ds::Down|ds::Caught|(r.beastSits()?0u:unsigned(ds::Passenger))))&&!r.spectating();}   // on a monster's back he is held as a passenger is, and its camera is this one
}
    void Runtime::flycamStatus(const char* what){
        std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"FLYCAM "<<what;
        if(flycamCamera&&flycamCamera->held()){
            const auto& v=flycamView;
            o<<" at "<<v.at[0]<<" "<<v.at[1]<<" "<<v.at[2]<<" yaw "<<std::setprecision(1)<<v.yaw*180/3.14159265358979<<" pitch "<<v.pitch*180/3.14159265358979<<std::setprecision(2)
             <<" stack "<<flycamCamera->depth()<<(flycamCamera->top()==flycamCamera->camera()?" top":" covered")<<" frames "<<flycamFrames;
        }else o<<" idle";
        if(flycamApis.observer.available()){
            if(auto r=flycamApis.observer.read())o<<" observer "<<(r->first?"on ":"off ")<<r->second[0]<<" "<<r->second[1]<<" "<<r->second[2];
            if(auto b=flycamApis.observer.noSave())o<<" nosave "<<int(*b);
        }
        auto anchor=anchorNow();
        if(anchor.pose.available){
            const auto& p=anchor.pose.position;
            o<<" sam "<<p[0]<<" "<<p[1]<<" "<<p[2];
            if((flycamCamera&&flycamCamera->held())||flycamPinning)o<<" pins "<<flycamPins<<(flycamPinning?" pinning":"")<<" sam_moved "<<std::hypot(p[0]-flycamSamAt[0],p[1]-flycamSamAt[1],p[2]-flycamSamAt[2]);
            const auto g=floorUnder(p[0],p[1],p[2]);o<<" sam_ground "<<(g.found?std::to_string(g.z):std::string("none"));
        }
        o<<" solid "<<solidsText();
        if(flycamCamera&&flycamCamera->held()&&flycamApis.cast){
            const auto g=mod::groundz::groundAt(flycamApis.cast,flycamView.at[0],flycamView.at[1],std::nullopt);
            o<<" cam_ground "<<(g.found?std::to_string(g.z):std::string("none"));
        }
        o<<"\n";note(o.str().c_str());
    }
    void Runtime::flycamObserver(bool on){
        auto& ob=flycamApis.observer;
        if(!ob.available())return;
        if(on){
            if(!flycamNoSaveWas){flycamNoSaveWas=ob.noSave();if(flycamNoSaveWas)ob.setNoSave(1);}   // no save records the override
            flycamObserving=ob.set(flycamView.at);
        }else{
            if(flycamObserving)ob.clear();
            flycamObserving=false;
            if(flycamNoSaveWas){ob.setNoSave(*flycamNoSaveWas);flycamNoSaveWas.reset();}
        }
    }
    void Runtime::flycamStop(const char* why){
        if(flycamObserving||flycamNoSaveWas)flycamObserver(false);
        if(flycamCamera&&flycamCamera->held())flycamCamera->pop(why);
        if(flycamInputHeld&&flycamInput.give){flycamInput.give();flycamInputHeld=false;}
        if(flycamPinning)flycamReleaseFrom=mod::nowMs();
        flyEnd();
        flycamStatus((std::string("stopped (")+why+")").c_str());
    }
    bool Runtime::tapped(unsigned vk) const {
        const bool down=rawKeyDown(vk);if(!flycamInputHeld)return down;
#ifdef _WIN32
        return keyTaps.down(vk,down,GetTickCount());   // the clock of the messages' own times
#else
        return keyTaps.down(vk,down,uint32_t(mod::nowMs()));
#endif
    }
    // He stays on his feet while his player builds; who sat down before that gets up when a job is played (about as long as its countdown).
    void Runtime::flycamAwake(uint64_t now){
        const bool away=flyEditing||flycamPinning;if(!away&&!flyHeldUp&&!flyUp&&!flyRise.rising())return;
        if(!passengerReady())return;
        const uint64_t porter=anchorNow().entity;const auto& api=passengerApi.still;using Say=mod::passenger::Rise::Say;
        if(away){if(flyAwake.hold(porter,api)&&!flyHeldUp){flyHeldUp=true;note("FLYCAM sam does not sit down to rest meanwhile\n");}}
        else if(flyHeldUp){flyHeldUp=false;flyAwake.release(porter,api);}
        if(flyUp||flyRise.rising()){const bool key=flyUp;flyUp=false;flyRise.tick(key,porter,api,now);const auto say=flyRise.say();
            if(say!=Say::Nothing)note(say==Say::Started?"FLYCAM sam was resting: he gets up\n":say==Say::Up?"FLYCAM sam is up\n":"FLYCAM sam did not get up\n");}
    }
    void Runtime::flycamPin(uint64_t now){
        if(!flycamPinning)return;
        const bool flying=flycamCamera&&flycamCamera->held();
        // A loading screen (the view comes back from far away) is waited out: let go in it he fell from where nothing was under him any more (live 2026-12-25).
        const bool world=inWorldNow();const auto u=world?mod::ui::State{}:mod::ui::read(*sampler,sampler->base,cache.available);const bool loads=!world&&u.flagsKnown&&(u.flags&mod::ui::LoadingMask);
        if((!world&&!loads)||(cache.local.flags&(ds::Down|ds::Caught|ds::Passenger))){flycamPinning=false;note("FLYCAM sam no longer held: not in play\n");return;}
        if(loads){if(flycamReleaseFrom)flycamReleaseFrom=now;return;}
        const auto anchor=anchorNow();
        if(!anchor.pose.available)return;
        const auto& p=anchor.pose.position;const auto& q=flycamSamT.position;
        if(std::hypot(p[0]-q[0],p[1]-q[1],p[2]-q[2])>0.3&&movePorter(flycamSamT,false))++flycamPins;
        if(!flying&&!flycamObserving){
            const auto g=floorUnder(q[0],q[1],q[2]);
            const bool back=g.found&&std::fabs(g.z-q[2])<3;
            const bool none=!back&&g.found&&g.z<q[2]-3&&now-flycamReleaseFrom>=1500;                 // the land is there, and what he stood on is not: it was taken away while he built
            if(back||none||now-flycamReleaseFrom>=20000){flycamPinning=false;if(none)letDown("what he stood on is gone");
                note(("FLYCAM sam released: "+std::string(back?"the ground under him is back":none?"what he stood on is gone":"no ground after 20 s")+" after "+std::to_string(now-flycamReleaseFrom)+" ms, pins "+std::to_string(flycamPins)+"\n").c_str());}
        }
    }
    bool Runtime::flycamStart(const std::optional<mod::flycam::View>& from,std::string& why){
        if(!flycamAllowed(*this)){why="not in play";return false;}
            if(!flycamApis.stack.available()){why="no camera stack";return false;}
            auto anchor=anchorNow();
            if(!anchor.entity||!anchor.pose.available){why="no porter";return false;}
            // Start from the view shown now (the top camera's pose), else 6 m behind and 3 m above Sam.
            std::optional<mod::flycam::View> start=from;
            const auto across=[this](uint64_t camera,float none){float f=0;return camera&&sampler&&sampler->read(camera+mod::flycam::CameraFov,&f,4)&&f>10&&f<150?f:none;};
            if(const uint64_t player=flycamApis.stack.player(anchor.entity))
                if(auto st=flycamApis.stack.stack(player);st&&!st->empty()&&st->back()){
                    flycamAcross=across(st->back(),70);
                    if(!start){const auto p=flycamApis.stack.read(st->back());if(p.available){mod::puppet::Transform t;t.position=p.position;t.rotation=p.rotation;start=mod::flycam::viewOf(t);}}}
            if(!start){mod::flycam::View v;v.at=anchor.pose.position;v.at[2]+=3;v.pitch=0.3;start=v;}
            flycamView=*start;flycamSamAt=anchor.pose.position;flycamFrames=0;
            flycamSamT.position=anchor.pose.position;flycamSamT.rotation=anchor.pose.rotation;flycamPins=0;
            const auto t=mod::flycam::transform(flycamView);
            if(!t){why="the start view is not finite";return false;}
            flycamCamera=std::make_unique<mod::spectate::PushedCamera>(flycamApis.stack,[this](const std::string& row){note(("FLYCAM "+row).c_str());});
            if(!flycamCamera->push(anchor.entity,*t,why)){flycamCamera.reset();return false;}
            flycamOwn=across(flycamCamera->camera(),70);
            if(flycamInput.take&&flycamInput.take())flycamInputHeld=true;
            flycamLastFrame=mod::nowMs();flycamStatus("started");return true;
    }
    // What the game's own camera sees now.
    std::optional<mod::flycam::View> Runtime::gameView(){
        const auto anchor=anchorNow();if(!anchor.entity||!flycamApis.stack.available())return std::nullopt;
        if(const uint64_t player=flycamApis.stack.player(anchor.entity))if(const auto st=flycamApis.stack.stack(player);st&&!st->empty()&&st->back()){
            const auto p=flycamApis.stack.read(st->back());if(p.available){mod::puppet::Transform t;t.position=p.position;t.rotation=p.rotation;return mod::flycam::viewOf(t);}}
        return std::nullopt;}
    bool Runtime::cameraBehind(const std::array<float,9>* faces){
        if(!sampler||!flycamReady()||!flycamApis.turn||!flycamApis.stack.available())return false;
        const auto anchor=anchorNow();const uint64_t player=anchor.entity?flycamApis.stack.player(anchor.entity):0;if(!player||!anchor.pose.available)return false;
        const auto& r=faces?*faces:anchor.pose.rotation;return flycamApis.turn(player,float(std::atan2(double(r[3]),double(r[4]))),.14f);}
    void Runtime::flycamLens(const mod::flycam::Lens& l){if(flycamApis.lens&&flycamCamera&&flycamCamera->held()&&std::isfinite(l.across)&&l.across>=5&&l.across<=140)flycamApis.lens(flycamCamera->camera(),l);}
    // The game's camera, ground and streaming calls, found once on a thread of their own. False: not yet.
    bool Runtime::flycamReady(){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!flycamTried){
            auto* sp=&*sampler;
            if(!flycamJob.ready([this,sp]{
                FlycamApis a;
                try{a.stack=mod::spectate::nativeStackApi(*sp,[this]{return gameGate.thread()==currentThread();});}catch(const std::exception& e){a.why+=std::string("stack: ")+e.what()+"; ";}
                try{a.observer=mod::flycam::nativeObserver(*sp);}catch(const std::exception& e){a.why+=std::string("observer: ")+e.what()+"; ";}
                try{a.cast=mod::groundz::native(*sp);}catch(const std::exception& e){a.why+=std::string("ray: ")+e.what()+"; ";}
                a.turn=mod::flycam::nativeTurn(*sp);
                a.lens=[](uint64_t camera,const mod::flycam::Lens& l){   // the mod's own camera, while it is held
                    const float v[6]={l.nearFuzzy,l.nearSharp,l.farFuzzy,l.farSharp,l.softNear,l.softFar};std::memcpy(reinterpret_cast<void*>(camera+mod::flycam::CameraFov),&l.across,4);std::memcpy(reinterpret_cast<void*>(camera+mod::flycam::CameraNearFuzzy),v,sizeof v);};
                return a;}))return false;
            flycamTried=true;flycamApis=flycamJob.job.get();
            note(("FLYCAM ready: stack "+std::string(flycamApis.stack.available()?"yes":"no")+", observer "+(flycamApis.observer.available()?"yes":"no")+", ray "+(flycamApis.cast?"yes":"no")+(flycamApis.why.empty()?"":" ("+flycamApis.why+")")+"\n").c_str());
            flycamInput=mod::spectate::nativeInput();
        }
#else
        flycamTried=true;
#endif
        return true;
    }
    // Something pressed: a key a player uses, a mouse button, anything on the controller.
    bool Runtime::anyKey() const {
        for(unsigned vk:{0x01u,0x02u,0x08u,0x09u,0x0Du,0x1Bu,0x20u,0x10u,0x11u,0x25u,0x26u,0x27u,0x28u,0x57u,0x41u,0x53u,0x44u,0x45u,0x46u,0x43u,0x51u,0x52u})if(tapped(vk))return true;
        if(config.playKey&&ownKey(config.playKey))return true;
        uint8_t mouse=0;const auto pad=flyPad(&mouse);auto far=[](int16_t v){return std::abs(int(v))>14000;};return mouse||pad.buttons||far(pad.lx)||far(pad.ly)||pad.leftTrigger>60||pad.rightTrigger>60;}
    void Runtime::tickTour(uint64_t now){
        using St=mod::jobs::State;const auto* run=jobGlue?jobGlue->runner():nullptr;const bool ready=run&&run->state()==St::Ready&&!jobGlue->goAt();
        if(tourAt){
            const bool held=flycamCamera&&flycamCamera->held(),any=anyKey();const bool skipped=any&&!tourKeys;tourKeys=any;
            const char* why=!held?"":skipped?"a key ended the flight":!ready?"the job goes on":flyHurt(now)?"Sam is being hurt":now>=tourAt+uint64_t(tourFlight->length())?"the way was shown":nullptr;
            if(!why)return;
            if(held)flycamStop(why);
            note(("TOUR over after "+std::to_string(now-tourAt)+" ms: "+(held?why:"the camera was taken")+"\n").c_str());tourAt=0;tourFlight.reset();return;}
        if(!ready||!config.jobTour||!config.overlay||flyEditing||flyWanted||!mod::overlay::drawing()||!mod::jobclient::serverId(run->job().id)||tourSeen.count(run->digest())||run->job().start.anywhere){tourStillAt=0;return;}
        // Once he stands still with nothing pressed: he is there, and not on his way through.
        const auto& p=cache.local.position;const bool moved=std::hypot(p[0]-tourStood[0],p[1]-tourStood[1],p[2]-tourStood[2])>.25;
        if(moved||anyKey()||(finder&&finder->shown())||(cache.local.flags&ds::Vehicle)||!flycamAllowed(*this)){tourStood={float(p[0]),float(p[1]),float(p[2])};tourStillAt=now;return;}
        if(!tourStillAt)tourStillAt=now;
        if(now<tourStillAt+900||!flycamReady())return;
        if(const auto cams=mod::jobs::opening(run->job());!cams.empty()){tourSeen.insert(run->digest());std::vector<std::string> ids;for(auto* c:cams)ids.push_back(c->id);filmAsk(run->job(),ids,"opening");return;}   // the opening its builder made
        tourSeen.insert(run->digest());std::string why;flyBlood.reset();flyBloodAt=0;
        if(!flycamStart(std::nullopt,why)){note(("TOUR not flown: "+why+"\n").c_str());return;}
        tourFlight.emplace(run->job(),flycamView,[this](double x,double y,double z){const auto g=floorNear(x,y,z);return g.found&&std::fabs(g.z-z)<60?double(g.z):z;});
        if(tourFlight->length()<=0){flycamStop("nothing to fly along");tourFlight.reset();return;}
        tourAt=now;tourKeys=true;note(("TOUR of "+run->job().name+": "+std::to_string(int(tourFlight->length()))+" ms, "+std::to_string(mod::tour::places(run->job()).size())+" places\n").c_str());
    }
    void Runtime::tickFlycam(uint64_t now){
        tickTour(now);if(behindAt&&now>=behindAt&&!(flycamCamera&&flycamCamera->held())){behindAt=0;cameraBehind();}
        flycamPin(now);flycamAwake(now);if(along.on()&&!alongDraft&&!flyEditing)tickAlong(now);   // asked from the ground (the finder)
        if(!config.puppetProbe||!sampler||flycamCommand.empty())return;
        const bool flying=flycamCamera&&flycamCamera->held();if(flycamInputHeld)keyTaps.begin(mod::keytaps::taken());
        // The job played from the air begins once Sam stands at its start.
        if(flyPlay&&!flying&&!flycamPinning){flyPlay=false;if(editor)strandboxEdit("dry",now);}
        if(flycamTold&&now>=flycamTold){flycamTold=0;if(const auto v=gameView()){char b[120];std::snprintf(b,sizeof b,"FLYCAM the game's camera looks yaw %.1f pitch %.1f\n",v->yaw*57.2957795,v->pitch*57.2957795);note(b);}}
        if(!flying&&!flyWanted&&!commandWaiting(flycamCommand))return;   // (the hold on Sam ran above)
        if(!flycamReady())return;
        const bool allowed=flycamAllowed(*this);
        if(flying){
            if(!allowed){flycamStop("the game is not in play (menu, event, room, down, caught, riding or watching)");return;}
            switch(flycamCamera->where()){
                case mod::spectate::PushedCamera::Where::Gone:flycamStop("the camera left the stack");return;
                case mod::spectate::PushedCamera::Where::Covered:flycamStop("the game pushed its own camera over it");return;
                default:break;}
            if(flyEditing){flyTick(now);if(!flyEditing||!commandWaiting(flycamCommand))return;}   // a test's status line is answered in flight too
            else if(!beastSits()&&!talkView()&&!filmOn()&&flycamEscEdge.pressed(tapped(0x1b),now)){flycamStop("Esc");return;}
            if(flycamInput.poll){}   // the frame drains the mouse; Esc held back from the game is read above
            if(flycamObserving)flycamApis.observer.set(flycamView.at);
            if(now-flycamLastStatus>=1000){flycamLastStatus=now;flycamStatus("flying");}
        }
        if(flyWanted){
            // The key in a room or a scene is answered at once (no). Back to building and what he opened in the finder wait for that too: down at the end of
            // his own job he gets up first.
            using W=mod::flyedit::Wish::Step;const bool keeps=flyRides()||(flyResume&&!allowed),first=!flyWish.waits();const uint64_t of=jobGlue?jobGlue->serial():0;
            if(first)flyWishOf=of;
            const auto step=of!=flyWishOf?W::Over:flyWish.step(mod::overlay::drawing()&&!flying&&keeps,now,flyResume?mod::flyedit::Wish::BackMs:mod::flyedit::Wish::AskMs);   // over: he has taken another job by now
            if(step==W::Open){flyWanted=false;flyOpen();return;}
            if(step==W::Over){flyStay();note("STRANDBOX he does not leave Sam after all\n");}
            else if(first){if(editor)editor->hide();note(flyRides()?"STRANDBOX the view opens once he is off the vehicle\n":"STRANDBOX the view opens once he is up again\n");}}   // (his draft was opened just now, and with it the older menu)
        if(!commandWaiting(flycamCommand))return;
        const auto text=takeCommand(flycamCommand);
        const auto c=mod::flycam::parse(text,mod::runStamp());
        using K=mod::flycam::Command::Kind;
        if(c.kind==K::None){note("FLYCAM ignored a malformed or foreign line\n");return;}
        if(c.kind==K::Status){flycamStatus("status");return;}
        if(c.kind==K::Outline){solidsOutline=c.flag;note(("FLYCAM outline "+std::string(c.flag?"on":"off")+": "+solidsText()+"\n").c_str());solidsTell();return;}
        if(c.kind==K::Behind){flycamTold=now+700;const auto to=mod::puppet::turned(c.yaw);note(cameraBehind(c.hasLook?&to:nullptr)?c.hasLook?"FLYCAM the game's camera is turned\n":"FLYCAM the game's camera is put behind him\n":"FLYCAM behind refused\n");return;}
        if(c.kind==K::Off){if(flycamCamera&&flycamCamera->held())flycamStop("command");else note("FLYCAM off: not flying\n");return;}
        if(c.kind==K::On){
            if(flycamCamera&&flycamCamera->held()){note("FLYCAM on: already flying\n");return;}
            std::string why;if(!flycamStart(std::nullopt,why))note(("FLYCAM refused: "+why+"\n").c_str());
            return;
        }
        if(!(flycamCamera&&flycamCamera->held())){note("FLYCAM refused: not flying (send `on` first)\n");return;}
        switch(c.kind){
            case K::Goto:flycamView.at=c.v;if(c.hasLook){flycamView.yaw=c.yaw;flycamView.pitch=c.pitch;}break;
            case K::Move:for(int i=0;i<3;++i)flycamView.at[i]+=c.v[i];break;
            case K::Look:flycamView.yaw=c.yaw;flycamView.pitch=c.pitch;break;
            case K::Lens:{float v[7]{};if(sampler)sampler->read(flycamCamera->camera()+mod::flycam::CameraFov,v,4),sampler->read(flycamCamera->camera()+mod::flycam::CameraNearFuzzy,v+1,24);
                char b[200];std::snprintf(b,sizeof b,"FLYCAM lens was %.1f across, near fuzzy %.2f sharp %.2f, far fuzzy %.2f sharp %.2f, soft %.3f %.3f; the game's %.1f\n",v[0],v[1],v[2],v[3],v[4],v[5],v[6],flycamAcross);note(b);flycamLens(c.lens);return;}
            case K::Make:if(!flyEditing||!editor||!mod::creator::find(c.item)||!(mod::creator::whole(c.item)||mod::creator::together(c.item))){note("FLYCAM refused: no such item, or nothing is being built\n");return;}
                flyBegin(c.item,mod::flyedit::Point{c.v[0],c.v[2],c.v[1]},now);note(("FLYCAM made "+c.item+"\n").c_str());return;
            case K::Observer:if(c.flag){flycamPinning=true;flycamReleaseFrom=0;}flycamObserver(c.flag);if(!c.flag&&flycamPinning)flycamReleaseFrom=now;flycamStatus(c.flag?"observer on":"observer off");return;
            case K::Aim:{
                const auto a=mod::flycam::aim(flycamApis.cast,flycamView,c.range);
                std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"FLYCAM AIM ";
                if(a.found)o<<a.at[0]<<" "<<a.at[1]<<" "<<a.at[2]<<" distance "<<a.distance<<" hits "<<a.hits;else o<<"none ("<<a.why<<") hits "<<a.hits;
                const auto g=a.found?mod::groundz::groundAt(flycamApis.cast,a.at[0],a.at[1],a.at[2]):mod::groundz::Ground{};
                if(a.found)o<<" ground_under "<<(g.found?std::to_string(g.z):std::string("none"));
                o<<"\n";note(o.str().c_str());return;}
            default:break;
        }
        if(const auto t=mod::flycam::transform(flycamView))flycamCamera->write(*t);
        if(flycamObserving)flycamApis.observer.set(flycamView.at);
        flycamStatus("moved");
    }
    // Sam's own camera, for what lies in the world while a job is played (arena.h): the one on top of the stack, read every frame.
    void Runtime::placesLook(){
        arenaCamera=0;if(!sampler||!flycamReady()||!flycamApis.stack.available())return;
        if(const uint64_t porter=anchorNow().entity)if(const uint64_t player=flycamApis.stack.player(porter))
            if(const auto st=flycamApis.stack.stack(player);st&&!st->empty())arenaCamera=st->back();
        if(arenaCamera)solidsLook(arenaEye);
    }
    void Runtime::placesFrame(){
        if(!arenaCamera||flyEditing||!sampler)return;
        const auto p=flycamApis.stack.read(arenaCamera);if(!p.available){arenaCamera=0;return;}
        mod::overlay::Camera c;c.at=p.position;for(size_t i=0;i<9;++i)c.rotation[i]=p.rotation[i];
        float fov=0;if(sampler->read(arenaCamera+mod::flycam::CameraFov,&fov,4)&&fov>10&&fov<150)c.fov=fov;
        arenaEye=c.at;for(size_t i=0;i<3;++i)arenaAhead[i]=double(c.rotation[3+i]);{std::array<double,9> r;for(size_t i=0;i<9;++i)r[i]=double(c.rotation[i]);wildSees(r);}c.flames=wildFlames();c.cords=partyCords();c.solid=solids();c.outline=solidsOutline;mod::overlay::camera(c);
    }
    void Runtime::flycamFrame(){
        if(!flycamCamera||!flycamCamera->held())return;
        const uint64_t now=mod::nowMs();
        const double dt=flycamLastFrame&&now>flycamLastFrame?double(now-flycamLastFrame)/1000.0:0;flycamLastFrame=now;
        if(filmFrame(now))return;
        if(talkView()){if(flycamInput.poll)(void)flycamInput.poll();talkCamera(now);if(const auto t=mod::flycam::transform(flycamView))flycamCamera->write(*t);return;}
        if(tourAt&&tourFlight){if(flycamInput.poll)(void)flycamInput.poll();const double ms=double(now-tourAt);flycamView=tourFlight->at(ms);if(const auto t=mod::flycam::transform(flycamView))flycamCamera->write(*t);
            // It sees as far across as the game's camera where it leaves it and where it comes back.
            const double u=std::clamp(std::min(ms/mod::tour::LeaveMs,(tourFlight->length()-ms)/mod::tour::BackMs),0.,1.);float v[6]{};mod::flycam::Lens l;l.across=float(flycamAcross+(flycamOwn-flycamAcross)*u*u*(3-2*u));if(sampler&&sampler->read(flycamCamera->camera()+mod::flycam::CameraNearFuzzy,v,sizeof v)){l.nearFuzzy=v[0];l.nearSharp=v[1];l.farFuzzy=v[2];l.farSharp=v[3];l.softNear=v[4];l.softFar=v[5];flycamLens(l);}
            return;}
        if(beastSits()){beastCamera(dt);return;}   // it stays behind the monster he leads
        mod::flycam::Input in;
        if(flycamInput.poll){const auto s=flycamInput.poll();in.mouseDx=s.mouseDx;in.mouseDy=s.mouseDy;}
        auto key=[](unsigned vk){return rawKeyDown(vk)?1.0:0.0;};
        auto place=[&](char us){return key(flyBoard.at(us));};in.forward=place('W')-place('S');in.right=place('D')-place('A');in.up=place('E')-place('Q');
        in.fast=rawKeyDown(0x10);in.slow=rawKeyDown(0x11);
        if(flyEditing){
            if(flyHand&&flyHand->open()&&(in.mouseDx||in.mouseDy)){const float quick=1.5f*std::max(1.f,float(mod::overlay::size().second)/1080);flyCx+=float(in.mouseDx)*quick;flyCy+=float(in.mouseDy)*quick;flyCursor=true;flyPadUsed=false;}
            if(flyReturn!=FlyReturn::No||flyWriting||askUp()||(flyHand&&flyHand->open()))in=mod::flycam::Input();   // on the way back: the view waits at Sam's place
            else{const auto pad=flyPad();
                auto stick=[](int16_t v){const double x=v/32767.0,d=0.18;return std::fabs(x)<d?0.0:(x>0?x-d:x+d)/(1-d);};
                in.forward=std::clamp(in.forward+stick(pad.ly),-1.0,1.0);in.right=std::clamp(in.right+stick(pad.lx),-1.0,1.0);
                in.up=std::clamp(in.up+(pad.rightTrigger-pad.leftTrigger)/255.0,-1.0,1.0);if(pad.buttons&0x80)in.fast=true;   // the right stick pressed: fast
                constexpr double TurnPerSecond=2.2;   // radians, a stick held fully
                in.mouseDx+=int32_t(stick(pad.rx)*TurnPerSecond*std::min(dt,mod::flycam::MaxStep)/mod::flycam::MouseRadians);
                in.mouseDy-=int32_t(stick(pad.ry)*TurnPerSecond*std::min(dt,mod::flycam::MaxStep)/mod::flycam::MouseRadians);}}
        // On its way somewhere (flyLook): any wish of the player's ends that.
        if(flyGlide.at){
            if(in.forward||in.right||in.up||std::abs(in.mouseDx)+std::abs(in.mouseDy)>12)flyGlide.at=0;
            else{const double u=double(now-flyGlide.at)/double(mod::flycam::GlideMs);flycamView=mod::flycam::between(flyGlide.from,flyGlide.to,u);if(u>=1)flyGlide.at=0;in=mod::flycam::Input();}}
        flycamView=mod::flycam::step(flycamView,in,dt);
        if(const auto t=mod::flycam::transform(flycamView))if(flycamCamera->write(*t)){++flycamFrames;if(flyEditing)flyCamera(*t);}
    }
    // ---- Strandbox from the air ------------------------------------------------------------------------------------------
    namespace {
    constexpr double FlyNearMetres=500;      // Sam's ground stays loaded with the focus this near (game_offsets.md: about 600)
    constexpr uint64_t FlyReturnMs=20000;
    // After a long way the focus stays on the place he comes back to for this long before the camera goes. The ground there is
    // no sign that it is loaded: it still read under Sam with the view 1.2 km away, the override was cleared at once and the
    // game put its own loading screen up, and was not in play for the 24 s after it (live sf4, 2026-12-22). A place is loaded about 3 s
    // after the focus comes to it (live fc1).
    constexpr uint64_t FlySettleMs=8000;
    }
    // The controller now: the real one, or a pad script's (tests); mouse: its buttons (1 left, 2 right).
    mod::pad::Gamepad Runtime::flyPad(uint8_t* mouse) const {
        mod::pad::Gamepad g;mod::debugmenu::nativeGamepad(g);
        if(padShared.enabled.load(std::memory_order_acquire)){std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad p;mod::pad::Keys k;
            if(padShared.player.sample(mod::nowMs(),p,&k)){g.buttons|=p.buttons;if(p.lx||p.ly){g.lx=p.lx;g.ly=p.ly;}if(p.rx||p.ry){g.rx=p.rx;g.ry=p.ry;}
                g.leftTrigger=std::max(g.leftTrigger,p.leftTrigger);g.rightTrigger=std::max(g.rightTrigger,p.rightTrigger);if(mouse)*mouse=k.mouseButtons;}}
        return g;
    }
    void Runtime::flyStay(){flyWanted=false;flyWish={};flyResume.reset();flyWas.reset();}   // the next time he leaves from where he is then
    bool Runtime::flyRides() const {const auto f=cache.local.flags;return (f&ds::Vehicle)||((f&ds::Passenger)&&!beastSits());}
    bool Runtime::amongOthers() const {
        using S=mod::jobs::State;const auto* r=jobGlue?jobGlue->runner():nullptr;const auto st=r?r->state():S::Idle;
        return (st==S::Held||st==S::Running||st==S::Suspended)&&r->others()>0;}
    void Runtime::flyOpen(){
        if(!editor||!editor->active()){note("STRANDBOX not flying: no draft is open\n");return;}
        std::string why;
        if(cache.local.flags&ds::Vehicle)why="get off the vehicle first";
        else if(!flycamApis.cast)why="the ground cannot be read in this game build";
        else if(!flycamApis.observer.available())why="the world cannot follow the camera in this game build";
        if(!why.empty()||!flycamStart(flyResume,why)){
            strandboxSay("cannot leave Sam now: "+why);
            // The older menu takes the game's keys: only where his view can never leave him.
            const bool ever=flycamApis.cast&&flycamApis.observer.available()&&flycamApis.stack.available();
            if(ever&&finder&&mod::overlay::drawing())editor->hide(),finder->say(cache.local.flags&(ds::Down|ds::Caught)?"Not while you are down.":"Not right now.",mod::nowMs());
            else strandboxShow();
            return;}
        // Tried out, he is back where he was before it: the job may have left him far from here, or up in the air on what stands at its beginning again.
        if(flyResume&&flyWas){flycamSamT=*flyWas;flycamSamAt=flyWas->position;}
        flyWas.reset();
        flyResume.reset();flyReturn=FlyReturn::No;flyEditing=true;flyingKey=config.strandboxKey?config.strandboxKey:0xffffu;flyBlood.reset();flyBloodAt=0;
        if(flySongs()||!flyHand){flyHand=std::make_unique<mod::flyedit::Hand>(mod::creator::items(),mod::creator::bar());flyHand->speaks([](const std::string& t){return common::tongue::say(t);});}
        if(!flyPainter)flyPainter=std::make_unique<mod::creator::Painter>([this](double x,double y,double z){const auto g=floorNear(x,y,z);return g.found&&std::fabs(g.z-z)<60?double(g.z):z;},
            [this](double x,double y,double z){const auto land=insideHill()?std::nullopt:mod::groundz::landAt(rays(),mod::groundz::MuleLayer,x,y,z);return land&&std::fabs(*land-z)<60?*land:z;});
        flyKits();flyHand->mine(mod::creator::mine(*editor));
        editor->ground([this](double x,double z,double y)->std::optional<double>{const auto g=floorNear(x,z,y);if(g.found&&std::fabs(g.z-y)<60)return double(g.z);return std::nullopt;});
        flyShelf(true);
        if(editor->things().size()<=1&&!flyHand->open()){flyHand->open(true);flyHand->point(0,mod::flyedit::Hand::npos);}   // nothing made yet: a whole job to begin with
        if(!flyLock.take&&sampler)flyLock=mod::dialog::nativeLock(*sampler,0x4d464c59);   // 'MFLY'
        flyLocked=flyLock.take&&flyLock.take();
        flyBoard=mod::keyplace::here();flySteps(0);flycamPinning=true;flycamReleaseFrom=0;flycamObserver(true);editor->hide();mod::creator::deal(uint32_t(mod::nowMs()));
        note(("STRANDBOX flying"+std::string(flyLocked?"":" (the controls could not be locked)")+"\n").c_str());
    }
    // The first flights (firststeps.h): what he has tried is kept in mod/firststeps.txt; who has jobs of his own already is not told how.
    mod::firststeps::Seen Runtime::flySeen() const {return {flyHand->open(),editor->things().size(),editor->revision(),flyHand->item(),{flycamView.at[0],flycamView.at[1],flycamView.at[2]}};}
    void Runtime::flySteps(uint64_t now){
        if(modFolder.empty()||!flyHand||!editor)return;
        const auto file=modFolder/"firststeps.txt";
        if(!flyGuide){std::string kept;{std::ifstream f(file);std::getline(f,kept);}bool built=!editor->kits().empty();std::error_code e;
            for(std::filesystem::directory_iterator i(modFolder/"jobs",e),end;!built&&!e&&i!=end;i.increment(e))built=i->is_regular_file(e)&&i->path().filename().string().rfind("autosave",0)!=0;
            flyGuide=std::make_unique<mod::firststeps::Guide>(kept,built);if(!flyGuide->over())note("STRANDBOX first steps\n");}
        if(!now)flyGuide->begin(flySeen());else if(!flyGuide->over())flyGuide->saw(flySeen(),now);   // what it sees costs a look at everything placed
        if(flyGuide->changed()){std::string why;if(!common::replaceFile(file,flyGuide->kept(),why))note(("STRANDBOX first steps not kept: "+why+"\n").c_str());}}
    // The things of his own (kits.h): one file each in jobs/kits, read once, written and deleted as he keeps and deletes them.
    void Runtime::flyKits(){
        if(flyKitsRead||!editor||modFolder.empty())return;
        flyKitsRead=true;std::vector<mod::kits::Kit> all;std::error_code e;
        for(std::filesystem::directory_iterator i(modFolder/"jobs"/"kits",e),end;!e&&i!=end&&all.size()<mod::kits::KitsMax;i.increment(e)){
            if(i->path().extension()!=".json")continue;
            std::ifstream f(i->path(),std::ios::binary);std::string text((std::istreambuf_iterator<char>(f)),{}),why;
            if(auto k=mod::kits::decode(text,&why))all.push_back(std::move(*k));else note(("STRANDBOX own thing "+i->path().filename().string()+" is not read: "+why+"\n").c_str());}
        note(("STRANDBOX own things: "+std::to_string(all.size())+"\n").c_str());editor->kits(std::move(all));
    }
    void Runtime::flyKeep(const std::string& id,const std::string& text){
        try{const auto dir=modFolder/"jobs"/"kits";std::filesystem::create_directories(dir);std::string why;
            if(!common::replaceFile(dir/(id+".json"),text+"\n",why))throw std::runtime_error(why.empty()?"the file cannot be written":why);
            note(("STRANDBOX kept "+id+"\n").c_str());
        }catch(const std::exception& e){note(("STRANDBOX "+id+" was not kept: "+e.what()+"\n").c_str());flySay="It could not be written to disk; you have it until you close the game";flyGood=false;}
        if(flyHand)flyHand->mine(mod::creator::mine(*editor));
    }
    // A saved job goes to jobs/deleted, where a player finds it again; an older one of that name there makes room.
    void Runtime::flyDiscard(const std::string& file,uint64_t now){
        std::error_code e;const auto dir=modFolder/"jobs",to=dir/"deleted";const std::string n=file+".dsjob.json";
        std::filesystem::create_directories(to,e);std::filesystem::remove(to/n,e);e.clear();std::filesystem::rename(dir/n,to/n,e);
        note(("STRANDBOX deleted "+file+(e?": "+e.message():std::string())+"\n").c_str());
        flySay=e?"It could not be deleted":"Deleted. It is still in the folder jobs/deleted";flyGood=!e;flySaidAt=now;flySayUntil=now+5000;flyShelf(true);
    }
    void Runtime::flyForget(const std::string& id){
        auto k=editor->kits();k.erase(std::remove_if(k.begin(),k.end(),[&](auto& x){return x.id==id;}),k.end());editor->kits(std::move(k));
        std::error_code e;std::filesystem::remove(modFolder/"jobs"/"kits"/(id+".json"),e);note(("STRANDBOX forgot "+id+"\n").c_str());if(flyHand)flyHand->mine(mod::creator::mine(*editor));
    }
    // The shelf "Save and share": publish, save, copy, a new job, the saved ones.
    void Runtime::flyShelf(bool read){
        if(!editor||!flyHand)return;
        if(read)flySaved_=strandboxDrafts();
        const std::string why=!jobWorker?"Only on a server that takes jobs: the main server does":jobPolicy&&jobPolicy->jobs=="nobody"?"This server takes no jobs":"";
        flyDeeds=mod::creator::deeds(*editor,flySaved_,why,config.jobFinder?std::string():"Only where players can find each other: on the main server",[&]{mod::creator::Along a;a.on=along.on();a.mine=along.mine();a.by=along.by();for(auto& b:along.others())a.with.push_back(b.name);a.open=alongOpen;return a;}(),homesStay());{auto all=mod::creator::placed(*editor,worldPoint(flycamView.at));flyDeeds.insert(flyDeeds.begin(),all.begin(),all.end());}flyHand->share(mod::creator::deedItems(flyDeeds));
    }
    void Runtime::flyDeed(const std::string& id,uint64_t now){
        const std::string what=id.substr(3);note(("STRANDBOX taken: "+what+"\n").c_str());
        auto say=[&](const std::string& t,bool good){flySay=t;flyGood=good;flySaidAt=now;flySayUntil=now+6000;};
        if(what.rfind("see ",0)==0){editor->apply("sel "+what.substr(4),{},now);flyLook(false);return;}
        if(what.rfind("light ",0)==0){const auto r=editor->apply("set "+what,{},now);say(r.line,r.ok);return;}   // the whole job's, or from the chosen place on
        for(auto& d:flyDeeds)if(d.id==id&&!d.card.tag.empty()){say(d.card.text,false);return;}               // not yet: why
        if((what=="publish"||what=="save"||what=="trial"||what=="stay")&&editor->draft().name=="New job"){editor->apply("sel none",{},now);flyThen=id;flyWrite(true);flyTyped.clear();return;}   // its name first, then on
        if(what=="publish"){say("Publishing...",true);strandboxEdit("publish",now);}
        else if(what=="trial"){
            auto j=mod::jobs::parse(editor->document());if(!j){say("The job could not be read back",false);return;}
            say("Asking the server...",true);jobWorker->post({"trial","POST",api::JobTrial,"{\"job\":"+::json::quote(mod::jobs::encodePaste(*j))+"}"});}
        else if(what=="together"){along.open();alongDraft=editor->draftSerial();say("Asking the server...",true);}
        else if(what=="stay"||what=="hub")homesPut(now,what=="hub");
        else if(what=="alone"){if(auto q=along.leave())jobWorker->post(*q);say("You build alone again",true);}
        else if(what.rfind("along ",0)==0)alongJoin(what.substr(6),now);
        else if(what=="earlier"){   // the version before the one open: what is open now goes to a file of its own first
            const auto& d=editor->draft();const unsigned n=d.version;std::string why;const auto r=editor->apply("save",{},now);
            if(!r.ok||modFolder.empty()||!common::replaceFile(modFolder/"jobs"/(r.file.substr(0,40)+"-v"+std::to_string(n)+".dsjob.json"),r.text,why)){say(r.ok?"It could not be saved first: "+why:"It cannot be saved as it is: "+r.line,false);return;}
            say("Asking the server...",true);flyEarlierOf={editor->draftSerial(),editor->revision()};jobWorker->post({"earlier","GET",std::string(api::Job)+"?id="+d.id+"&version="+std::to_string(n-1),""});}
        else if(what=="save"){say("Saved: "+editor->draft().name,true);strandboxEdit("save",now);}
        else if(what=="copy"){say("Copied. Paste it to a friend",true);strandboxEdit("copy",now);}
        else{
            flySave();
            if(what=="new"){mod::jobeditor::Here h;h.known=true;h.at=flyAim.at;h.region=gameArea;if(!flyAim.found){say("Look at the ground where it should start",false);return;}const auto r=editor->apply("new",h,now);say(r.ok?"A new job: it starts here":r.line,r.ok);if(r.ok){flyHand->open(true);flyHand->point(0,mod::flyedit::Hand::npos);}}
            else{const auto was=editor->draftSerial();flyGood=true;strandboxEdit(what,now);                          // open FILE, open paste
                if(editor->draftSerial()!=was){say("Opened: "+editor->draft().name,true);const auto& s=editor->draft().start.at;   // to its start, from the south
                    flycamView.at={s.x,s.z-28,s.y+24};flycamView.yaw=0;flycamView.pitch=0.7;}
                else if(flyGood)say("It could not be opened",false);}   // the reason, when one was said
            editor->hide();}
        flyShelf(true);
    }
    // The server has the draft: down to its start, where the others are asked as for any job.
    void Runtime::strandboxTrial(const mod::jobclient::Answer& ans,uint64_t){
        if(!editor)return;
        if(ans.status!=200){strandboxSay(ans.status==404?"not here: this server cannot do that yet":"the server said no: "+(ans.status?mod::jobclient::errorOf(ans.body):std::string("no answer")));return;}
        std::string id;try{id=json::parse(ans.body).get("id").string();}catch(const std::exception&){}
        if(!mod::jobclient::serverId(id)){strandboxSay("the server's answer cannot be read");return;}
        note(("STRANDBOX the draft is tried with others as "+id+"\n").c_str());
        if(!flyEditing)return;
        editor->dryFrom(std::nullopt);editorTrial=true;editorTrialId=id;flyBack(FlyReturn::Play);
    }
    // A published job to change (the finder): his own for its next version, someone else's as a copy of his own; the view goes to its start.
    void Runtime::strandboxBuild(const mod::jobclient::Answer& ans,uint64_t now){
        if(!editor)return;
        auto no=[&](const std::string& why){note(("STRANDBOX not opened to change: "+why+"\n").c_str());if(finder)finder->say("It could not be opened: "+why,now);};
        if(ans.status!=200){no(ans.status?mod::jobclient::errorOf(ans.body):std::string("no answer"));return;}
        std::string why;const auto got=mod::jobclient::jobOf(ans.body,&why);if(!got){no(why);return;}
        flySave();
        if(!editor->load(got->job,&why)){no(why);return;}
        if(!got->mine)editor->apply("fork",editorHere(),now);
        note(("STRANDBOX opened "+editor->draft().name+(got->mine?" for its next version\n":" as a copy of his own\n")).c_str());
        if(jobGlue&&jobGlue->runner()){jobGlue->unload();}
        flySay=got->mine?"Your job: P publishes its next version":"Your own copy now: change what you like";flyGood=true;flySaidAt=now;flySayUntil=now+8000;
        const auto& s=editor->draft().start.at;mod::flycam::View v;v.at={s.x,s.z-28,s.y+24};v.yaw=0;v.pitch=0.7;flyResume=v;flyWanted=true;
    }
    // The version before, from the server, in the place of the one open.
    void Runtime::strandboxEarlier(const mod::jobclient::Answer& ans,uint64_t now){
        if(!editor||!flyEditing)return;
        auto say=[&](const std::string& t,bool good){note(("STRANDBOX the version before: "+t+"\n").c_str());flySay=t;flyGood=good;flySaidAt=now;flySayUntil=now+8000;};
        // What he did while the server was asked is in no file: it stays, and he chooses again.
        if(flyEarlierOf!=std::make_pair(editor->draftSerial(),editor->revision())){say("You changed something meanwhile, so it stays. Choose the version again",false);return;}
        std::string why;const auto got=ans.status==200?mod::jobclient::jobOf(ans.body,&why):std::nullopt;
        if(!got||!got->mine||!editor->load(got->job,&why)){say("It could not be opened: "+(ans.status!=200?ans.status?mod::jobclient::errorOf(ans.body):std::string("no answer"):why),false);return;}
        flySaved=editor->revision();const auto& s=editor->draft().start.at;flycamView.at={s.x,s.z-28,s.y+24};flycamView.yaw=0;flycamView.pitch=0.7;editor->hide();
        say("Version "+std::to_string(editor->draft().version)+" is back. Publish it again and it is the newest",true);flyShelf(true);}
    // ---- Building one job with others (buildalong.h) ----
    void Runtime::alongJoin(const std::string& id,uint64_t now){
        if(!editor||!jobWorker)return;
        for(auto& r:alongOpen)if(r.id==id){if(auto q=along.leave())jobWorker->post(*q);
            flySave();along.join(r);note(("STRANDBOX builds along: "+r.id+" of "+r.by+"\n").c_str());flySay="Going along with "+r.by+"...";flyGood=true;flySaidAt=now;flySayUntil=now+6000;return;}
        flySay="It is no longer built";flyGood=false;flySaidAt=now;flySayUntil=now+4000;}
    void Runtime::tickAlong(uint64_t now){
        if(!editor||!jobWorker)return;
        if(along.on()&&alongDraft&&(editor->draftSerial()!=alongDraft||!editor->active())){note("STRANDBOX another draft: no longer built together\n");alongDraft=0;if(auto q=along.leave())jobWorker->post(*q);}
        if(flyEditing&&now>=alongListAt){alongListAt=now+8000;jobWorker->post({"along-list","GET",std::string(api::Jobs)+"?sort=new",""});}
        if(!along.on()||(alongDraft&&(!flyEditing||flyReturn!=FlyReturn::No)))return;                      // on the ground he plays it: nothing is sent, nothing changes
        const auto look=mod::flycam::forward(flycamView);
        if(auto q=along.next(*editor,{flycamView.at,std::atan2(double(look[0]),double(look[1]))*180/3.141592653589793},now))jobWorker->post(*q);}
    void Runtime::alongAnswer(const mod::jobclient::Answer& ans,uint64_t now){
        if(!editor)return;
        using N=mod::buildalong::Along::News;const auto before=along.others().size();const auto t=along.answer(ans,*editor,now);
        auto say=[&](const std::string& s,bool good){flySay=s;flyGood=good;flySaidAt=now;flySayUntil=now+7000;note(("STRANDBOX together: "+s+"\n").c_str());};
        if(t.news==N::Began){alongDraft=editor->draftSerial();say("Open: others here can build along now, from Save and share",true);}
        else if(t.news==N::Opened){alongDraft=editor->draftSerial();if(jobGlue&&jobGlue->runner())jobGlue->unload();say("You build along with "+along.by(),true);
            const auto& s=editor->draft().start.at;mod::flycam::View v;v.at={s.x,s.z-28,s.y+24};v.yaw=0;v.pitch=0.7;editor->hide();if(flyEditing)flycamView=v;else{flyResume=v;flyWanted=true;}}
        else if(t.news==N::Over){alongDraft=0;say(t.say,false);}
        // What everyone has now, for whoever compares two games' logs.
        if(along.on()&&alongDraft&&editor->revision()!=alongTold&&!editor->ahead()){alongTold=editor->revision();const auto text=editor->text();char c[16];std::snprintf(c,sizeof c,"%08x",mod::route::crc32(reinterpret_cast<const uint8_t*>(text.data()),text.size()));
            note(("STRANDBOX together: the draft is "+std::string(c)+", "+std::to_string(editor->things().size())+" things\n").c_str());}
        if(along.on()&&along.others().size()!=before){std::string who;for(auto& b:along.others())who+=(who.empty()?"":", ")+b.name;note(("STRANDBOX together with: "+(who.empty()?std::string("nobody"):who)+"\n").c_str());if(along.others().size()>before&&t.news!=N::Opened)say(along.others().back().name+" builds along",true);}
    }
    // The flight is over, whatever ended it.
    void Runtime::flyEnd(){
        if(!flyEditing)return;
        flyWrite(false);flySave();flyShow(mod::nowMs(),true);if(flyHand)flyHand->open(false);if(flyKeys){flyKeys=false;if(editorKeys.give)editorKeys.give();}
        if(flyGuide)flyGuide->end();
        flyEditing=false;flyingKey=0;flyReturn=FlyReturn::No;mod::overlay::publish(nullptr);
        if(flyHand&&editor)for(auto& l:flyHand->stop())editor->apply(l,{},mod::nowMs());
        if(flyLocked&&flyLock.give)flyLock.give();
        flyLocked=false;flyAim={};flySay.clear();
    }
    // Groups he wants to look at stand there as they are in the draft; changed or moved, they come again once he leaves them alone for a moment.
    // Their tags are far above a job's own (nextTrapKey), so neither takes the other's away.
    void Runtime::flyShow(uint64_t now,bool none){
        auto post=[&](const std::string& l){jobPosts.push_back({"puppet.cargo",l});};
        auto away=[&](FlyShown& s){if(s.tag)post("despawn tag "+std::to_string(s.tag));s.tag=0;s.line.clear();};
        if(none&&editor)editor->showNone();
        auto shown=editor?editor->shownNow():std::set<std::string>();
        if(editor&&editor->showsAll()&&!none){std::set<std::string> now_;for(auto& s:flyShown)now_.insert(s.first);shown=mod::jobaction::standing(editor->draft(),worldPoint(flycamView.at),now_);
            if(editor->dragging())for(auto& id:editor->selected())shown.erase(id);}   // away until it is let go
        for(auto i=flyShown.begin();i!=flyShown.end();){bool stays=false;if(!none&&editor&&shown.count(i->first))for(auto& o:editor->draft().objects)stays|=o.id==i->first&&!o.fixed();
            if(stays)++i;else{away(i->second);i=flyShown.erase(i);}}
        if(none||!editor||shown.empty())return;
        for(auto& o:editor->draft().objects){if(o.fixed()||!shown.count(o.id))continue;
            auto& s=flyShown[o.id];std::string why;const auto l=mod::jobaction::shown(o.spawn,1,jobFacts(),&why);
            const std::string wants=l?l->text:"! "+why;
            if(wants!=s.wants){s.wants=wants;s.since=now;if(!l){away(s);s.line=wants;if(!editor->showsAll())flySay="Not shown: "+why;flyGood=false;flySaidAt=now;flySayUntil=now+4000;}continue;}
            if(!l||wants==s.line||(!s.line.empty()&&now<s.since+1200))continue;
            away(s);s.tag=0xf00000+(++flyShownTag&0xfffff);s.line=wants;post(mod::jobaction::shown(o.spawn,s.tag,jobFacts())->text);}
    }
    // Back to Sam, or to the job's start to play it: the world is loaded there first, so nobody falls and no loading screen comes.
    void Runtime::flyBack(FlyReturn to){
        flyReturn=to;flyReturnFrom=mod::nowMs();
        double yaw=0;
        if(to==FlyReturn::Play){flyUp=true;flyResume=flycamView;flyWas=flycamSamT;if(flyGuide){flyGuide->plays(flyReturnFrom);flySteps(flyReturnFrom);}
            const auto& at=editor->dryStart();flycamSamT.position={at.x,at.z,at.y};flycamSamAt=flycamSamT.position;
            // He looks where he has to go first.
            if(const auto goal=mod::jobs::looksTo(editor->draft());goal&&mod::route::ground(*goal,at)>.5)yaw=std::atan2(goal->x-at.x,goal->z-at.z);
            flycamSamT.rotation=mod::puppet::turned(yaw);}
        const auto& p=flycamSamT.position;
        const bool farAway=std::hypot(p[0]-flycamView.at[0],p[1]-flycamView.at[1])>FlyNearMetres;
        flySettleMs=farAway?FlySettleMs:0;flyGlide.at=0;flyBelow.reset();
        if(farAway||to==FlyReturn::Play){flycamView.at={p[0]-6*std::sin(yaw),p[1]-6*std::cos(yaw),p[2]+4};flycamView.yaw=yaw;flycamView.pitch=0.4;}
        flycamApis.observer.set(flycamView.at);
    }
    // Writing a name or a message: the keyboard is the text's until Enter (kept) or Esc (left as it was).
    void Runtime::flyWrite(bool on){
        if(on==flyWriting)return;
        flyWriting=on;if(on)writesNow|=2u;else writesNow&=~2u;flyKeeps=false;flyAsked=false;flyWritePad=0xffff;
        if(on){flyAsks=editor->writing();flyTyped=common::tongue::say(flyAsks.text);if(editorKeys.take)editorKeys.take();note(("STRANDBOX writing: "+flyAsks.what+"\n").c_str());}
        else{if(editorKeys.give)editorKeys.give();if(flyHand)flyHand->stop();}   // what is still held down counts for nothing
    }
    bool Runtime::flyType(uint64_t now){
        auto presses=editorKeys.presses?editorKeys.presses():std::vector<mod::chat::Press>{};presses.insert(presses.end(),chatScripted.begin(),chatScripted.end());chatScripted.clear();
        using P=mod::chat::Press;
        // Ready words, up and down through them: on a controller they are the only ones, so the first is there already.
        {const uint16_t was=flyWritePad;flyWritePad=flyPad().buttons;const uint16_t now_=uint16_t(flyWritePad&~was);if(now_)flyPadUsed=true;else if(!presses.empty())flyPadUsed=false;
         if(!flyAsked){flyAsked=true;using W=mod::creator::Words;flyIdeas=mod::creator::ideas(*editor,flyKeeps?W::Own:flyAsks.what=="What they say"?W::Says:flyAsks.what=="What they call out"?W::Calls:flyAsks.what=="An answer to it"?W::Answers:flyAsks.what=="What the sign says"?W::Signs:flyAsks.most==mod::jobs::MessageMax?W::Message:flyAsks.what=="Name of the job"?W::Job:W::Thing,common::tongue::foreign());for(auto& x:flyIdeas)x=common::tongue::say(x);flyIdea=flyIdeas.size()-1;
             flyReady=false;if(flyPadUsed&&flyTyped.empty()){flyIdea=0;flyTyped=flyIdeas[0];flyReady=true;}}
         for(auto b:{std::pair<uint16_t,P::Kind>{0x1,P::Up},{0x2,P::Down},{0x8,P::Down},{0x4,P::Up},{0x1000,P::Enter},{0x2000,P::Escape}})if(now_&b.first){P x{};x.kind=b.second;presses.push_back(x);}
         if(now_&0x4000)flyTyped.clear();}
        for(auto& p:presses){
            if(p.kind==P::Up||p.kind==P::Down){const size_t n=flyIdeas.size();flyIdea=p.kind==P::Down?(flyIdea+1)%n:(flyIdea+n-1)%n;flyTyped=flyIdeas[flyIdea];flyReady=true;continue;}
            if(flyReady&&p.kind==P::Char)flyTyped.clear();   // his own words instead of the ready ones
            flyReady=false;
            if(p.kind==P::Char){if(unicode::shows(p.ch)&&unicode::characters(flyTyped)<flyAsks.most)unicode::append(flyTyped,p.ch);}
            else if(p.kind==P::Back){if(!flyTyped.empty())flyTyped=unicode::cut(flyTyped,flyTyped.size()-1);}
            else if(p.kind==P::Escape){flyThen.clear();flyWrite(false);return true;}
            else if(p.kind==P::Enter){const auto r=editor->apply((flyKeeps?"keep ":"write ")+flyTyped,{},now);if(r.ok&&r.effect==mod::jobeditor::Effect::Keep)flyKeep(r.file,r.text);note(("STRANDBOX write: "+routeJson(r.line)+"\n").c_str());
                flySay=r.line;flyGood=r.ok;flySaidAt=now;flySayUntil=now+3500;if(r.ok){flyWrite(false);if(!flyThen.empty())flyDeed(std::exchange(flyThen,std::string()),now);}return true;}}
        return false;
    }
    // A job with a name of its own is saved under it whenever he comes down or plays it; the last draft is kept in any case.
    void Runtime::flySave(){
        if(!editor||!editor->active()||editor->draft().name=="New job"||!editor->valid()||editor->revision()==flySaved)return;
        flySaved=editor->revision();strandboxEdit("save",mod::nowMs());
    }
    // A whole job around the point aimed at, turned the way the view looks, every part of it on its own ground; one step of undo.
    void Runtime::flyBegin(const std::string& id,const mod::flyedit::Point& at,uint64_t now){
        const auto look=mod::flycam::forward(flycamView);const auto lies=flyLies(id,at,std::atan2(double(look[0]),double(look[1]))*180/3.14159265358979);const double h=lies.heading,up=std::min(lies.up,8.);std::vector<std::string> made;unsigned refused=0;
        auto run=[&](const std::string& l){const auto r=editor->apply(l,{},now);note(("STRANDBOX "+routeJson(l)+": "+routeJson(r.line)+"\n").c_str());refused+=!r.ok;};
        const bool any=id=="start:surprise",had=editor->things().size()>1;
        editor->apply("batch begin",{},now);
        for(auto& p:mod::creator::parts(id)){
            if(!p.what.empty()){auto on=mod::creator::spot(p,at,h);const bool apart=p.apart&&lies.apart;const auto g=p.level||apart?mod::groundz::Ground{}:floorNear(on.x,on.z,at.y);if(g.found)on.y=g.z;else if(p.level)on.y+=up;else if(apart)on.y=*lies.apart;
                for(auto& l:mod::creator::lines(p,on,h))run(l);made.push_back(editor->selected().empty()?std::string():editor->selected().front());
                if(!p.level&&!apart&&!g.found&&!made.back().empty()){if(flyAfloatOf!=editor->draftSerial())flyAfloat.clear();flyAfloatOf=editor->draftSerial();   // no ground there yet: flyLand
                    for(auto& o:editor->things())if(o.id==made.back())flyAfloat.push_back({o.id,o.at});}}
            for(auto l:p.then){if(const auto n=l.find('@');n!=std::string::npos){const size_t k=size_t(std::atoi(l.c_str()+n+1));l=l.substr(0,n)+(k<made.size()?made[k]:std::string());}run(l);}
            // A ring that lies flat on a slope hangs over the highest land under it, or he falls past it (live 2026-12-26: on the rocks beside it).
            if(p.what==mod::forcekinds::of(mod::forcekinds::Id::Portal).name&&!p.level&&!made.back().empty())for(auto& o:editor->things())if(o.id==made.back()){
                const double hangs=o.at.y+o.lift*.1,more=std::abs(o.tilt)<75?0:mod::creator::overLand(o.at.x,o.at.z,hangs,double(o.radius),[&](double x,double z)->std::optional<double>{const auto g=floorNear(x,z,hangs);if(!g.found)return std::nullopt;return double(g.z);});
                if(more>0)run("set lift "+std::to_string(o.lift+int(std::ceil(more*10))));
                break;}}   // (what people in it say is in English there: every player reads it in his own language)
        if(mod::creator::together(id)){run("sel none");for(auto& m:made)run("seladd "+m);if(made.size()>1)run("group");}   // one thing from here on, to be turned and moved as such
        if(any&&editor->draft().name=="New job")run("write "+common::tongue::say(mod::creator::ideas(*editor,mod::creator::Words::Job,common::tongue::code()!="en").front()));   // a name that fits it
        editor->apply("batch end",{},now);if(any){mod::creator::deal(uint32_t(now));if(!had&&!refused){flyBelow.reset();flyLook(true);}}   // another one the next time; and all of it to look at, M goes back down
        const auto* k=mod::creator::find(id);flySay=refused?"Some of it could not be placed here":(any?"\""+editor->draft().name+"\"":k?k->name:id)+(mod::creator::together(id)?" placed: turn it, move it, or place another":any&&lies.tight()>.5?" placed: there is little room for it here, and flat, open ground suits it better":" placed: change anything, or press play");flyGood=!refused;flySaidAt=now;flySayUntil=now+5000;
    }
    // How it lies around the place he points at: a whole job turns to where it has room, a scene stands the way he looks. What is in the hand is looked at a little at a time (mod_runtime_scenery.cpp).
    mod::creator::Land Runtime::flyGround(double y){return [this,y](double x,double z)->std::optional<double>{const auto g=floorNear(x,z,y);if(!g.found)return std::nullopt;return double(g.z);};}
    mod::creator::Built Runtime::flyBuilt(double y){
        if(insideHill())return {};                                                // in a tunnel everything has a roof
        return {[this,y](double x,double z)->std::optional<mod::creator::Built::Reach>{const auto r=mod::groundz::reachAt(rays(),mod::groundz::MuleLayer,x,z,y);if(!r)return std::nullopt;return mod::creator::Built::Reach{r->land,r->top};},
            [this](const mod::jobs::Point& a,const mod::jobs::Point& b){return mod::groundz::freeOf(rays(),mod::groundz::MuleLayer,{a.x,a.z,a.y},{b.x,b.z,b.y});}};}
    mod::creator::Lie Runtime::flyLies(const std::string& id,const mod::flyedit::Point& at,double heading){
        const auto land=flyGround(at.y);const auto v=mod::creator::parts(id);if(!mod::creator::whole(id))return mod::creator::lie(v,at,heading,land);
        const uint64_t from=mod::nowUs();const auto l=mod::creator::room(v,at,heading,land,flyBuilt(at.y));
        if(l.heading!=heading||l.steep()>0){char b[200];std::snprintf(b,sizeof b,"STRANDBOX %s is turned by %.0f degrees to where it has room, steep %.1f, %u in what is built%s, %.0f m under a roof (%llu us)\n",id.c_str(),l.heading-heading,l.steep(),l.shut,l.unseen?", the first goal out of sight":"",l.under*60,(unsigned long long)(mod::nowUs()-from));note(b);}
        return l;}
    // What a ready job set down where the ground was not loaded (one is 600 m long) stands on it as soon as he is near, flying or trying the job.
    void Runtime::flyLand(uint64_t now){
        if(flyAfloat.empty()||now<flyAfloatAt+700)return;flyAfloatAt=now;
        if(!editor||!editor->active()||editor->draftSerial()!=flyAfloatOf){flyAfloat.clear();return;}
        const double x=flyEditing?double(flycamView.at[0]):cache.local.position[0],y=flyEditing?double(flycamView.at[1]):cache.local.position[2];
        for(size_t i=0;i<flyAfloat.size();){const auto [id,at]=flyAfloat[i];if(std::hypot(at.x-x,at.z-y)>300){++i;continue;}
            const auto g=floorNear(at.x,at.z,at.y);const auto z=g.found?std::optional<double>(g.z):groundFrom(at.x,at.z,at.y);
            if(!z){++i;continue;}
            const bool there=editor->landed(id,at,*z);char b[160];std::snprintf(b,sizeof b,"STRANDBOX %s stands on its ground now: %.2f m, it was put at %.2f%s\n",id.c_str(),*z,at.y,there?"":" (it is not there any more)");note(b);
            flyAfloat.erase(flyAfloat.begin()+long(i));}}
    // The ready job in the hand, begun anew where he looks, and played. What was open is kept first, under its name or without one; what cannot be kept yet
    // stays, and the job is set into it.
    void Runtime::flyNow(const mod::flyedit::Out& out,uint64_t now){
        auto say=[&](const std::string& t){flyGood=false;flySay=t;flySaidAt=now;flySayUntil=now+6000;};
        if(out.leave!=mod::flyedit::Leave::PlayWhole){say(out.say);return;}
        for(auto& l:out.lines)editor->apply(l,{},now);
        const std::string id=flyHand->item();const auto at=flyAim.at;
        if(editor->things().size()>1&&editor->valid()){
            if(editor->revision()!=flySaved)strandboxEdit("save",now);
            mod::jobeditor::Here h;h.known=true;h.at=at;h.region=gameArea;const auto r=editor->apply("new",h,now);if(!r.ok){say(r.line);return;}
            editor->hide();}
        flyBegin(id,at,now);flyHand->placed();flyShelf(true);editor->dryFrom(std::nullopt);
        if(!editor->valid()){say("Not ready to play: "+(editor->errors().empty()?std::string("nothing to do yet"):editor->errors().front()));return;}
        editorTrial=false;flyBack(FlyReturn::Play);
    }
    mod::creator::View Runtime::flyView(){
        mod::creator::View v;v.turn=sceneryLie.of==flyHand->item()?sceneryLie.turn:0;v.deeds=flyDeeds;v.drawn=picksDrawn();v.editor=editor.get();v.hand=flyHand.get();v.aim=flyAim;v.pad=flyPadUsed;v.eye=flycamView.at;const auto look=mod::flycam::forward(flycamView);v.heading=std::atan2(double(look[0]),double(look[1]))*180/3.14159265358979;
        v.seen.chosen=editor->selected().size();v.seen.enemies=editor->chosenEnemies();v.seen.row=editor->canRow();v.seen.blank=editor->things().size()<=1;if(v.seen.chosen)v.seen.first=editor->selected().front();
        if(v.seen.chosen>1){std::string g;v.seen.grouped=true;for(auto& o:editor->things())if(std::find(editor->selected().begin(),editor->selected().end(),o.id)!=editor->selected().end()){if(o.group.empty()||(!g.empty()&&g!=o.group))v.seen.grouped=false;g=o.group;}}
        for(auto& r:mod::creator::settings(*editor))v.seen.settings.push_back({r.less,r.more,r.write});
        v.seen.words=editor->writing().most==mod::jobs::MessageMax?"message":v.seen.chosen?"name":"name the job";
        if(!flySay.empty()&&mod::nowMs()<flySayUntil){v.say=flySay;v.good=flyGood;v.saidAt=flySaidAt;}
        if(flyWriting){v.asks=flyAsks.what;v.typed=flyTyped;}
        for(auto& b:along.others())v.builders.push_back({b.name,b.at,b.heading,b.chosen});
        if(flyReturn!=FlyReturn::No)v.waiting=flyReturn==FlyReturn::Play?"Going there to play it":"Back to Sam";
        if(flyGuide&&flyGuide->shown(mod::nowMs())&&flyReturn==FlyReturn::No&&!flyWriting){v.steps.title=flyGuide->title();for(auto& r:flyGuide->rows(flyPadUsed,flyBoard.words("E Q")))v.steps.rows.push_back({flyPadUsed?r.key:flyBoard.words(r.key),r.text,r.done});}
        v.cursor=flyCursor;v.cx=flyCx;v.cy=flyCy;return v;
    }
    // The whole job from above and back to where he was, or the thing that is chosen now.
    void Runtime::flyLook(bool map){
        const auto things=editor->things();std::optional<mod::flycam::View> to;
        if(!map){if(!editor->selected().empty())for(auto& o:things)if(o.id==editor->selected().front())to=mod::flycam::facing({o.at.x,o.at.z,o.at.y},flycamView.yaw,o.radius);flyBelow.reset();}
        else if(flyBelow){to=*flyBelow;flyBelow.reset();}
        else{std::vector<mod::flycam::Vec3> p;for(auto& o:things){const double r=std::min(60.f,o.radius);for(auto [dx,dz]:{std::pair{-r,0.},{r,0.},{0.,-r},{0.,r}})p.push_back({o.at.x+dx,o.at.z+dz,o.at.y});}
            const auto z=mod::overlay::size();float fov=0;if(!sampler||!sampler->read(flycamCamera->camera()+mod::flycam::CameraFov,&fov,4)||fov<10||fov>150)fov=70;
            double w=0,h=0;for(auto& a:p)for(auto& b:p){w=std::max(w,std::fabs(a[0]-b[0]));h=std::max(h,std::fabs(a[1]-b[1]));}   // the longer way across the picture
            to=mod::flycam::over(p,h>w?1.5707963:0,fov,z.second?double(z.first)/z.second:16/9.);flyBelow=flycamView;}
        if(to){flyGlide={flycamView,*to,mod::nowMs()};note(("STRANDBOX view "+std::string(map?flyBelow?"from above":"back":"to "+editor->selected().front())+"\n").c_str());}
    }
    bool Runtime::flyHurt(uint64_t now){
        if(now<flyBloodAt+250||!sampler)return false;
        flyBloodAt=now;const auto anchor=anchorNow();if(!anchor.entity)return false;
        const auto blood=mod::groupsignals::readGauges(*sampler,mod::testmode::statusComponent(*sampler,sampler->base,anchor.entity)).blood;
        const bool hurt=blood&&flyBlood&&*blood<*flyBlood-0.01f;
        flyBlood=blood;return hurt;
    }
    // A gate needs no ground to be pointed at: the one in the hand floats before him, one that is carried stays as far away as it was taken.
    void Runtime::flyAir(const mod::scene::Scene& s,const mod::flycam::Aim& a,bool held){
        const auto isGate=[](const mod::scene::Object* o){return o&&o->asset==mod::scene::Gate;};const auto hangs=[](const mod::scene::Object& o){return mod::jobs::Point{o.at.x,o.at.y+o.lift*.1,o.at.z};};
        const auto* carried=held&&editor->dragging()&&!editor->selected().empty()?s.find(editor->selected().front()):s.find(flyAim.thing);
        const bool own=!carried&&flyAim.thing.empty()&&!flyHand->open()&&flyHand->item()==mod::scene::Gate;if(!own&&!isGate(carried))return;
        if(isGate(carried)&&!(held&&flyAirFar>0))flyAirFar=mod::gate::apart(hangs(*carried),flyAim.from);
        if(own)flyAirFar=0;
        const auto look=mod::flycam::forward(flycamView);const auto p=mod::gate::ahead(flyAim.from,{look[0],look[2],look[1]},own?mod::gate::Ahead:flyAirFar,own&&a.found?std::optional<double>(a.distance):std::nullopt,own?mod::gate::RadiusDefault:carried->radius,
            [this](double x,double y,double z){const auto g=floorNear(x,z,y);return g.found?double(g.z):y;});
        flyAim.air={true,p.at,p.yaw,p.tilt,p.up};
    }
    void Runtime::flyTick(uint64_t now){
        if(!editor||!editor->active()){flycamStop("the draft was closed");return;}
        if(now>=flyShelfAt+500){flyShelfAt=now;flyShelf(false);}
        flySteps(now);flyDraw();if(filmOn())return;   // it is the camera's picture: nothing is built now
        if(flyReturn!=FlyReturn::No){
            const auto& p=flycamSamT.position;const auto g=floorUnder(p[0],p[1],p[2]);
            // What he stood on may have been taken away while he built: then he is set down on the land under it.
            const bool low=flyReturn==FlyReturn::ToSam&&g.found&&g.z<p[2]-3&&now>=flyReturnFrom+1500;
            const bool there=g.found&&(std::fabs(g.z-p[2])<5||low)&&now>=flyReturnFrom+flySettleMs;
            if(!there&&now<flyReturnFrom+FlyReturnMs)return;
            const bool play=flyReturn==FlyReturn::Play&&there;
            if(flyReturn==FlyReturn::Play&&!there)strandboxSay("the start of the job did not load: back to Sam");
            if(there)flycamSamT.position[2]=g.z+0.1;
            if(play){movePorter(flycamSamT,true);cameraBehind(&flycamSamT.rotation);behindAt=now+120;}
            flycamStop(play?"to play the job":"back to Sam");flyPlay=play;
            return;}
        // A job he is in with others begins: he is needed on the ground, and it is not looked at from the air (hide and seek).
        if(amongOthers()){note("STRANDBOX a job with others is under way: back to Sam\n");flyBack(FlyReturn::ToSam);return;}
        flyShow(now);tickAlong(now);
        // Someone hurts him while his player is away: back to him at once, with the reason.
        if(flyHurt(now)){strandboxSay("Sam is being hurt: back to him");note("STRANDBOX Sam lost blood in flight\n");flyBack(FlyReturn::ToSam);return;}
        // Where the middle of the view meets the ground, and what is there.
        const auto a=mod::flycam::aim(flycamApis.cast,flycamView,600);
        flyAim=mod::flyedit::Aim();flyAim.found=a.found;flyAim.from=worldPoint(flycamView.at);
        const auto look=mod::flycam::forward(flycamView);
        const auto beyond=worldPoint({flycamView.at[0]+look[0]*600,flycamView.at[1]+look[1]*600,flycamView.at[2]+look[2]*600});
        flyAim.at=a.found?worldPoint(a.at):beyond;
        mod::scene::Scene s;s.load(editor->things());flyAim.thing=s.pick(flyAim.from,beyond,2);
        // A large piece of scenery is pointed at through its middle, not only at its foot; around that, things are placed on it.
        if(flyAim.thing.empty()){double best=0;for(auto& o:s.objects())if(const auto* k=mod::scenerykinds::find(o.asset)){
            const double x=o.at.x-flyAim.from.x,y=o.at.y+o.lift*.1+mod::scenerykinds::grown(*k,mod::scene::sizeOf(o)).h*.05-flyAim.from.y,z=o.at.z-flyAim.from.z,along=x*look[0]+z*look[1]+y*look[2],off=std::sqrt(std::max(0.,x*x+y*y+z*z-along*along));
            if(along>0&&off<=std::clamp(o.radius*.3,1.5,4.)&&(flyAim.thing.empty()||along<best)){best=along;flyAim.thing=o.id;}}}
        // A gate is pointed at through its ring.
        if(flyAim.thing.empty()){double best=0;for(auto& o:s.objects())if(o.asset==mod::scene::Gate){
            const double x=o.at.x-flyAim.from.x,y=o.at.y+o.lift*.1-flyAim.from.y,z=o.at.z-flyAim.from.z,along=x*look[0]+z*look[1]+y*look[2],off=std::sqrt(std::max(0.,x*x+y*y+z*z-along*along));
            if(along>0&&along<1500&&off<=std::max(double(o.radius)*.6,along*.02)&&(flyAim.thing.empty()||along<best)){best=along;flyAim.thing=o.id;}}}
        // A portal through its ring too.
        if(flyAim.thing.empty()){double best=0;for(auto& o:s.objects())if(o.asset==mod::forcekinds::of(mod::forcekinds::Id::Portal).name){const auto d=mod::forceart::door(o.id,{o.at.x,o.at.z,o.at.y},double(o.radius),double(o.yaw),double(o.tilt),double(o.lift),100);
            const double x=d.at[0]-flyAim.from.x,y=d.at[2]-flyAim.from.y,z=d.at[1]-flyAim.from.z,along=x*look[0]+z*look[1]+y*look[2],off=std::sqrt(std::max(0.,x*x+y*y+z*z-along*along));
            if(along>0&&off<=std::max(double(o.radius)*.8,along*.02)&&(flyAim.thing.empty()||along<best)){best=along;flyAim.thing=o.id;}}}
        // A sign is pointed at through its words.
        if(flyAim.thing.empty()){double best=0;for(auto& o:s.objects())if(o.kind==mod::scene::Kind::Sign){const double high=mod::signart::high(mod::scenejob::signOf(o));
            const double x=o.at.x-flyAim.from.x,y=o.at.y+o.lift*.1+high/2-flyAim.from.y,z=o.at.z-flyAim.from.z,along=x*look[0]+z*look[1]+y*look[2],off=std::sqrt(std::max(0.,x*x+y*y+z*z-along*along));
            if(along>0&&off<=std::max(std::clamp(high*.7,1.,12.),along*.02)&&(flyAim.thing.empty()||along<best)){best=along;flyAim.thing=o.id;}}}
        // A thing behind the hill is not pointed at.
        if(a.found&&!flyAim.thing.empty()){const auto& o=*s.find(flyAim.thing);auto t=o.at;if(o.asset==mod::scene::Gate||o.kind==mod::scene::Kind::Pick||o.kind==mod::scene::Kind::Sign)t.y+=o.lift*.1;
            if(std::hypot(t.x-flyAim.from.x,t.y-flyAim.from.y,t.z-flyAim.from.z)>a.distance+15+(mod::scenerykinds::is(o.asset)?o.radius:0))flyAim.thing.clear();}
        if(const auto* o=flyAim.thing.empty()?nullptr:s.find(flyAim.thing))flyAim.stays=o->kind==mod::scene::Kind::Camera;
        if(mod::creator::whole(flyHand->item())||mod::creator::together(flyHand->item()))flyAim.thing.clear();   // a whole job or scene goes where the view points, whatever stands there
        const auto seen=flyView().seen;
        // Between a place (an area, a checkpoint) and an enemy, whichever is chosen: what the link button would do.
        if(seen.chosen&&!flyAim.thing.empty()){using K=mod::scene::Kind;const auto* a1=s.find(editor->selected().front());const auto* a2=s.find(flyAim.thing);
            // A place, or somebody who has something to say: with one answer of theirs while that is what is set.
            const auto speaks=[&](const std::string& id){const auto* p=mod::jobs::personOf(editor->draft(),id);return p&&p->talk.any();};auto place=[&](const mod::scene::Object* x){return x->kind==K::Area||x->kind==K::Checkpoint||(x->kind==K::Person&&speaks(x->id))||x->kind==K::Pick;};
            const auto off=[&](const mod::scene::Object* from,const mod::scene::Object* to){if(mod::scenejob::brings(editor->draft(),editor->heeded(from->id),to->id))flyAim.link=mod::flyedit::Link::Off;};
            const bool both=a1&&a2&&a1->kind==K::Enemy&&a2->kind==K::Enemy&&a1->id!=a2->id;   // the one pointed at comes once the chosen one is beaten
            if(a1&&a2&&(both||(place(a1)&&a2->kind==K::Enemy)||(place(a2)&&a1->kind==K::Enemy))){
                const bool first=both||place(a1);flyAim.beaten=both;flyAim.link=mod::flyedit::Link::On;off(first?a1:a2,first?a2:a1);}
            // Scenery that moves is told to by a place, or by enemies that are beaten.
            const auto moves=[](const mod::scene::Object* o){return o&&(o->kind==K::Camera||(o->kind==K::Structure&&o->options.count("moves")>0));};const auto tells=[&](const mod::scene::Object* o){return o&&(place(o)||o->kind==K::Enemy);};
            if((moves(a1)&&tells(a2))||(moves(a2)&&tells(a1))){const auto* from=moves(a1)?a2:a1;const auto* to=moves(a1)?a1:a2;flyAim.moves=true;flyAim.films=to->kind==K::Camera;flyAim.beaten=from->kind==K::Enemy;flyAim.link=mod::flyedit::Link::On;off(from,to);}}
        if(flyWriting){flyType(now);return;}
        uint8_t mouse=0;const auto pad=flyPad(&mouse);auto k=[this](unsigned vk){return tapped(vk);};auto p=[&](uint16_t bit){return (pad.buttons&bit)!=0;};
        const bool typing=chatTyping.load()||askUp(),catalogue=flyHand->open(),click=k(0x01)||(mouse&1);
        if(pad.buttons||std::abs(pad.lx)>8000||std::abs(pad.rx)>8000){flyPadUsed=true;flyCursor=false;}else if(click||(!catalogue&&(k(flyBoard.at('W'))||k(flyBoard.at('A'))||k(flyBoard.at('S'))||k(flyBoard.at('D'))||k('H'))))flyPadUsed=false;
        mod::flyedit::Buttons b;
        if(!typing){
            b.act=p(0x1000);b.leave=p(0x2000);b.remove=p(0x4000);b.copy=b.slow=p(0x8000);b.left=p(0x100);b.right=p(0x200);b.open=p(0x20);b.next=p(0x8);b.prev=p(0x4);b.more=p(0x1);b.fewer=p(0x2);b.undo=p(0x40);b.play=p(0x10);b.map=p(0x80)&&std::abs(pad.lx)<8000&&std::abs(pad.ly)<8000&&!pad.leftTrigger&&!pad.rightTrigger;b.home=config.strandboxKey&&k(config.strandboxKey);
            if(catalogue){b.right|=k(0x09);b.remove|=k(0x2e);if(pad.lx>16000)b.next=true;if(pad.lx<-16000)b.prev=true;if(pad.ly>16000)b.more=true;if(pad.ly<-16000)b.fewer=true;}
            else{const bool ctrl=k(0x11);b.act|=click;b.leave|=k(0x1b);b.remove|=k(0x02)||k(0x2e)||(mouse&2);b.copy|=k('C');b.left|=k(flyBoard.at('Z'))&&!ctrl;b.right|=k(flyBoard.at('X'));b.open|=k(0x09);b.next|=k(0x27)||k(flyBoard.at('R'));b.prev|=k(0x25)||k(flyBoard.at('F'));b.more|=k(0x26)||k(flyBoard.at('T'));b.fewer|=k(0x28)||k(flyBoard.at('G'));
                b.write=k('N');b.add=ctrl;b.around=k('V');b.join=k('J');b.keep=k('K');b.map=k('M');b.share=k('P');b.help=k('H');b.larger=k(0xbb)||k(0x6b);b.smaller=k(0xbd)||k(0x6d);b.after=k(0x22);b.before=k(0x21);b.undo|=k(0x08)||(ctrl&&k('Z')&&flyBoard.at('W')!='Z');b.redo=ctrl&&k('Y');b.play|=k(0x0d);
                for(size_t i=0;i<flySlots.size();++i){const bool on=k(unsigned('1'+i));if(on&&!flySlots[i]){flyHand->slot(i);if(seen.chosen)editor->apply("sel none",{},now);}flySlots[i]=on;}}}
        // The catalogue: the keyboard writes the search, the mouse has a pointer.
        if(catalogue!=flyKeys){flyKeys=catalogue;if(catalogue){if(editorKeys.take)editorKeys.take();flyCursor=false;const auto z=mod::overlay::size();flyCx=float(z.first)/2;flyCy=float(z.second)/2;flyClick=click;}else if(editorKeys.give)editorKeys.give();}
        if(catalogue){
            using P=mod::chat::Press;using K=mod::flyedit::Key;auto presses=editorKeys.presses?editorKeys.presses():std::vector<P>{};presses.insert(presses.end(),chatScripted.begin(),chatScripted.end());chatScripted.clear();
            bool begins=false;   // Ctrl and Enter on a ready job: played at once
            for(auto& x:presses)switch(x.kind){case P::Char:flyHand->type(x.ch);break;case P::Back:flyHand->key(K::Erase);break;case P::Escape:flyHand->key(K::Close);break;case P::Enter:flyHand->key(K::Take);begins=k(0x11)&&!flyHand->open()&&flyHand->whole();break;
                case P::Up:flyHand->key(K::Up);break;case P::Down:flyHand->key(K::Down);break;case P::Left:flyHand->key(K::Left);break;case P::Right:flyHand->key(K::Right);break;default:break;}
            const auto z=mod::overlay::size();
            if(!flyCursor){flyCx=float(z.first)/2;flyCy=float(z.second)/2;}   // the pointer begins in the middle, once the picture's size is known
            if(z.first&&flyCursor){flyCx=std::clamp(flyCx,0.f,float(z.first));flyCy=std::clamp(flyCy,0.f,float(z.second));const auto l=mod::overlay::Layout::of(float(z.first),float(z.second),flyHand->shelves().size());const size_t n=flyHand->cards().size(),first=l.firstRow(flyHand->card(),n);size_t over=n,shelf=flyHand->shelves().size();
                for(size_t i=0;i<n;++i){const auto c=l.card(i,first);if(c.w>0&&c.has(flyCx,flyCy))over=i;}
                for(size_t i=0;i<flyHand->shelves().size();++i)if(l.shelf(i).has(flyCx,flyCy))shelf=i;
                const bool moved=flyCx!=flyWasX||flyCy!=flyWasY;flyWasX=flyCx;flyWasY=flyCy;if(moved&&over<n)flyHand->point(mod::flyedit::Hand::npos,over);   // looked at by pointing at it
                if(click&&!flyClick){if(shelf<flyHand->shelves().size())flyHand->point(shelf,mod::flyedit::Hand::npos);else if(over<n){flyHand->point(mod::flyedit::Hand::npos,over);flyHand->key(K::Take);}else if(l.detail.has(flyCx,flyCy))flyHand->key(K::Take);else if(!l.window.has(flyCx,flyCy))flyHand->open(false);}}
            // What closed it is still down: it counts for nothing until it is let go, not even in this tick (live ui6: the click that took a
            // card placed it as well).
            if(!flyHand->open()){flyHand->stop();flyClick=click;if(const auto t=flyHand->taken();!t.empty())flyDeed(t,now);else if(begins)flyNow(flyHand->begin(flyAim),now);return;}
        }
        flyClick=click;
        flyAir(s,a,b.act);
        auto out=flyHand->step(b,flyAim,seen,now);
        if(const auto t=flyHand->taken();!t.empty()){flyDeed(t,now);return;}
        for(auto l:out.lines){
            if(l=="view"){char b[120];std::snprintf(b,sizeof b,"view %.2f %.2f %.2f %ld %ld",flycamView.at[0],flycamView.at[2],flycamView.at[1],(std::lround(flycamView.yaw*57.29577951)%360+360)%360,-std::lround(flycamView.pitch*57.29577951));l=b;}
            if(l.rfind("forget kit:",0)==0){flyForget(l.substr(11));continue;}
            if(l.rfind("forget do:open ",0)==0){flyDiscard(l.substr(15),now);continue;}
            if(l.rfind("put start:",0)==0||l.rfind("put scene:",0)==0){flyBegin(l.substr(4,l.find(' ',4)-4),flyAim.at,now);continue;}
            const auto r=editor->apply(l,{},now);
            if(r.ok&&r.effect==mod::jobeditor::Effect::Film){std::vector<std::string> ids;for(size_t at=0;at<r.file.size();){const size_t e=std::min(r.file.find(' ',at),r.file.size());ids.push_back(r.file.substr(at,e-at));at=e+1;}filmAsk(editor->draft(),ids,"whoever builds",true);}
            if(l.rfind("moveto",0)!=0)note(("STRANDBOX "+routeJson(l)+": "+routeJson(r.line)+"\n").c_str());
            const bool sets=r.ok&&(l=="set walks route"||l=="set moves route");if(sets)flyHand->lend("patrol");   // the next points of it are in the hand
            if(r.ok&&(l.rfind("set song ",0)==0||l.rfind("put song:",0)==0)){songTried=now;const auto id=unsigned(std::atoi(l.c_str()+9));if(!musicDeck||musicDeck->song()!=id)playSong(id,"given a place",now);}
            if(!r.ok||sets||l=="del"||l=="group"||l=="ungroup"||(l.rfind("sel",0)==0&&l.rfind("sel ",0)!=0)||l.rfind("put kit:",0)==0||l=="undo"||l=="redo"||l.rfind("link",0)==0){flySay=r.line;flyGood=r.ok;flySaidAt=now;flySayUntil=now+3500;}}
        {const auto& on=editor->selected();if(on.empty()||(on.front().find('.')==std::string::npos&&mod::scenejob::routeOf(editor->draft(),on.front()).empty()))flyHand->back();}   // nothing with a route is chosen any more
        if(out.look!=mod::flyedit::Out::Look::No)flyLook(out.look==mod::flyedit::Out::Look::Map);
        if(out.size)overlaySize(out.size);
        if(out.keep){flyWrite(true);flyKeeps=true;flyAsks={"Name of your own thing","",mod::kits::NameMax};flyTyped.clear();return;}
        if(out.write||std::any_of(out.lines.begin(),out.lines.end(),[](auto& l){return l.rfind("put message",0)==0||l.rfind("put sign ",0)==0;})){flyWrite(true);return;}
        if(!out.say.empty()){flyGood=false;flySay=out.say;flySaidAt=now;flySayUntil=now+4000;}
        if(out.leave==mod::flyedit::Leave::PlayWhole)flyNow(out,now);
        if(out.leave==mod::flyedit::Leave::ToSam)flyBack(FlyReturn::ToSam);
        if(out.leave==mod::flyedit::Leave::PlayChosen){
            mod::jobs::Point eye{flycamView.at[0],flycamView.at[2],flycamView.at[1]};
            if(!editor->dryChosen(eye)){flyGood=false;flySay="Choose an enemy first.";flySaidAt=now;flySayUntil=now+4000;}
            else{editorTrial=false;flyBack(FlyReturn::Play);}}
        if(out.leave==mod::flyedit::Leave::Play||out.leave==mod::flyedit::Leave::PlayHere){
            editor->dryFrom(out.leave==mod::flyedit::Leave::PlayHere?std::optional<mod::jobs::Point>(flyAim.at):std::nullopt);
            if(!editor->valid()){flyGood=false;flySay="Not ready to play: "+(editor->errors().empty()?std::string("nothing to do yet"):editor->errors().front());flySaidAt=now;flySayUntil=now+6000;}
            else{editorTrial=false;flyBack(FlyReturn::Play);}}
    }
    void Runtime::flyCamera(const mod::puppet::Transform& t){
        mod::overlay::Camera c;c.at=t.position;for(size_t i=0;i<9;++i)c.rotation[i]=t.rotation[i];
        float fov=0;if(sampler&&sampler->read(flycamCamera->camera()+mod::flycam::CameraFov,&fov,4)&&fov>10&&fov<150)c.fov=fov;
        c.solid=solids();c.outline=solidsOutline;mod::overlay::camera(c);
    }
    // What the overlay shows is creator.h's picture of the draft, the hand and what they point at.
    void Runtime::flyDraw(){
        if(!flyPainter||!flyHand)return;
        solidsLook(flycamView.at);
        if(config.overlay){auto s=flyPainter->paint(flyView());sightLook(s,flycamView.at,mod::nowMs());if(songTold&&mod::nowMs()<songTold+6500)s.song=songNow;s.news=hudNews;std::string of;filmPaint(s,of);askPaint(s,of,mod::nowMs());for(auto& x:s.keys)x.first=flyBoard.words(x.first);for(auto& g:s.sheets)for(auto& r:g.rows)r.first=flyBoard.words(r.first);mod::overlay::publish(std::make_shared<mod::overlay::Scene>(std::move(s)));}
        if(!flyOverlayNoted&&(mod::overlay::drawing()||!mod::overlay::trouble().empty())){flyOverlayNoted=true;
            note(("OVERLAY "+(mod::overlay::trouble().empty()?std::string("drawing"):"not drawing: "+mod::overlay::trouble())+"\n").c_str());}
    }
    // The same in the game's own caption, where the overlay cannot draw.
    std::string Runtime::flyText() const {
        if(!flyEditing||!flyHand||!editor)return {};
        if(flyReturn!=FlyReturn::No)return "Strandbox\n"+std::string(flyReturn==FlyReturn::Play?"Going to the start of the job...":"Back to Sam...");
        if(flyWriting)return editor->draft().name+"\n"+flyAsks.what+": "+flyTyped+"_";
        mod::flyedit::Seen seen;seen.chosen=editor->selected().size();seen.enemies=editor->chosenEnemies();seen.blank=editor->things().size()<=1;std::string s=editor->draft().name+"\n";
        if(seen.chosen||flyHand->jobOpen()){const auto rows=mod::creator::settings(*editor);const size_t r=std::min(flyHand->row(),rows.empty()?size_t(0):rows.size()-1);if(!rows.empty())s+=rows[r].look.label+": "+(rows[r].look.toggle?rows[r].look.on?"on":"off":rows[r].look.value)+"\n";}
        s+=flyHand->text(flyAim,seen,flyPadUsed);
        if(!flySay.empty()&&mod::nowMs()<flySayUntil)s+="\n"+flySay;
        return s;
    }
    void Runtime::tickStageSet(uint64_t now){
        if(now<stageAt+100||!sampler)return;
        stageAt=now;
        const mod::jobs::Job* job=nullptr;
        if(editor&&editor->active())job=&editor->draft();   // while it is tried too: what stands stays
        else if(jobGlue&&jobGlue->runner()){using S=mod::jobs::State;const auto st=jobGlue->runner()->state();
            if(st!=S::Finished&&st!=S::Failed&&st!=S::Abandoned)job=&jobGlue->runner()->job();}
        const mod::jobs::Job* stays=homesJob();if(!job&&!stays&&stageSet.idle())return;
        if(!inWorldNow()&&!flyEditing)return;
#ifndef MOD_FAKE_NETWORK
        const auto anchor=anchorNow();if(!anchor.entity)return;
        if(stagePorter!=anchor.entity){stagePorter=anchor.entity;stageSet.forget();}   // another world
        // What is dragged is away until it is let go: it is not built again at every step, and the view does not meet it.
        {stageWants.clear();const std::vector<std::string> held=editor&&editor->dragging()?editor->selected():std::vector<std::string>();
            if(job)for(auto& o:job->objects)if(const auto* k=mod::buildkinds::find(o.structure);k&&std::find(held.begin(),held.end(),o.id)==held.end()){const auto& p=o.spawn.at;stageWants.push_back({o.id,k->type,{p.x,p.z,p.y},float(o.yaw)});}
            if(stays)for(auto& o:stays->objects)if(const auto* k=mod::buildkinds::find(o.structure)){const auto& p=o.spawn.at;stageWants.push_back({o.id,k->type,{p.x,p.z,p.y},float(o.yaw)});}}
        if(stageWants.empty()&&stageSet.idle())return;
        if(!constructRequest||!liveWrite){
            if(!liveWrite)try{auto writable=mod::mulegoal::nativeWritable();auto poke=mod::mulegoal::nativePoke();
                liveWrite=[writable,poke](uint64_t a,const void* from,size_t n){if(!writable(a,n))return false;poke(a,from,n);return true;};}catch(const std::exception&){}
            if(!constructRequest||!liveWrite){if(!stageNoted){stageNoted=true;note("STAGE structures cannot be built in this game build\n");}return;}}
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
        std::vector<mod::stageset::Seen> seen;std::map<uint32_t,mod::livebuild::Seen> objects;
        for(auto& s:mod::own_strand::readStructures(*sampler,sampler->base,imageSize)){if(s.owner!=2)continue;
            seen.push_back({s.record.id,s.record.state});mod::livebuild::Seen v;v.owner=s.owner;v.state=s.record.state;v.id=s.record.id;v.object=s.record.object;objects[v.id]=v;}
        // Never in a save: the writer skips a record with this bit (serverworld.h SkipBit).
        for(auto r:stageSet.records())if(auto it=objects.find(r);it!=objects.end()){uint8_t f=0;
            if(sampler->read(it->second.object+mod::serverworld::SkipAt,&f,1)&&!(f&mod::serverworld::SkipBit)){f|=mod::serverworld::SkipBit;liveWrite(it->second.object+mod::serverworld::SkipAt,&f,1);}}
        // A long bridge stands folded up until it has its materials (live bld1): it gets them, once, as from other players; the game then builds it.
        for(auto r:stageSet.records())if(auto it=objects.find(r);it!=objects.end()&&it->second.state==2&&!stageGiven.count(r)){uint8_t type=0;
            if(!sampler->read(it->second.object+mod::serverworld::TypeAt,&type,1)||(type!=32&&type!=35))continue;
            stageGiven.insert(r);if(!levelTried){levelTried=true;try{levelApi=mod::roads::nativeLevels(*sampler);}catch(const std::exception& e){note((std::string("LEVEL unavailable: ")+e.what()+"\n").c_str());}}
            if(levelApi.raise)note(("STAGE record "+std::to_string(r)+" materials: "+levelApi.raise(it->second.object,2)+"\n").c_str());}
        const auto focus=flyEditing?flycamView.at:anchor.pose.position;
        const auto step=stageSet.step(stageWants,seen,focus,now);
        auto* sp=&*sampler;
        for(auto r:step.remove)if(auto it=objects.find(r);it!=objects.end()){
            const bool gone=mod::livebuild::takeDown([sp](uint64_t a,void* o,size_t n){return sp->read(a,o,n);},liveWrite,sampler->base,it->second);
            stageSet.removed(r);note(("STAGE record "+std::to_string(r)+(gone?" taken down\n":" could not be taken down\n")).c_str());}
        for(auto& w:step.build){
            const double a=w.yaw*3.14159265358979/180,c=std::cos(a),s=std::sin(a);
            mod::puppet::Transform t;t.position=w.at;t.rotation={float(c),float(-s),0,float(s),float(c),0,0,0,1};   // rows right, forward, up; 0 north, 90 east
            // The height is the draft's own (where the view met the ground): a new look down would find the roof of the one it
            // replaces (live sg1: a turned shelter stood on its old self).
            const uint32_t id=constructRequest(w.type,t,{0x63d,0x63e});stageSet.made(w,id,now);
            note(("STAGE "+w.id+" type "+std::to_string(w.type)+" asked for as record "+std::to_string(id)+"\n").c_str());}
#endif
    }
    // The weather of the draft (seen while it is made) or of the run under way, in this game only; it blows over by itself.
    void Runtime::tickJobSky(uint64_t now){
        if(now<jobSkyAt+250||!sampler)return;
        jobSkyAt=now;
        const mod::jobs::Job* job=nullptr;
        if(editor&&editor->active())job=&editor->draft();
        else if(jobGlue&&jobGlue->runner()){using S=mod::jobs::State;const auto st=jobGlue->runner()->state();if(st==S::Held||st==S::Running||st==S::Suspended)job=&jobGlue->runner()->job();}
        const bool sky=job&&mod::jobs::weatherOf(*job);
        if(!sky||(!inWorldNow()&&!flyEditing)){if(!sky)jobSkyKey.clear();return;}
        const auto anchor=anchorNow();if(!anchor.entity)return;
        if(jobSkyPorter!=anchor.entity){jobSkyPorter=anchor.entity;jobSkyRenewed=0;}
        try{
            if(!jobWeather)jobWeather=mod::weather::nativeApi(*sampler);
            {std::string key;for(auto& o:job->objects)if(!o.weather.empty())key+=o.weather+std::to_string(int(o.spawn.at.x))+","+std::to_string(int(o.spawn.at.z))+","+std::to_string(o.spawn.spread)+";";
                if(!key.empty()&&(key!=jobSkyKey||now>=jobSkyRenewed+mod::skykinds::RenewMs)){
                    if(key!=jobSkyKey)note(("JOBSKY "+key+"\n").c_str());
                    jobSkyKey=key;jobSkyRenewed=now;unsigned slot=mod::skykinds::FirstSlot;
                    for(auto& o:job->objects)if(const auto* k=mod::skykinds::find(o.weather))
                        jobWeather->influence(k->mode==2?mod::weather::Mode::Storm:k->mode?mod::weather::Mode::Rain:mod::weather::Mode::Clear,{o.spawn.at.x,o.spawn.at.z,o.spawn.at.y},float(o.spawn.spread),mod::skykinds::LifetimeS,slot++);}}
        }catch(const std::exception& e){if(!jobSkyNoted){jobSkyNoted=true;note((std::string("JOBSKY unavailable: ")+e.what()+"\n").c_str());}}
    }
    // A lethal hit in a points match: back at the start in seconds, not through the Seam (comeback.h).
    void Runtime::tickJobBack(uint64_t now){
        tickJobBase(now);
        const mod::jobs::Runner* run=jobGlue?jobGlue->runner():nullptr;
        const auto* p=run&&run->state()==mod::jobs::State::Running?mod::jobs::pointsOf(run->job(),run->stage()):nullptr;
        mod::comeback::Seen s;s.match=p&&p->back&&!godmode.isOn();
        if((!s.match&&!jobBack.holds())||!sampler)return;
        if(!godReady()){if(!jobBackNoted){jobBackNoted=true;note("JOBBACK unavailable: a death goes the game's own way\n");}return;}
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);s.gone=u.flagsKnown&&(u.flags&mod::ui::LoadingMask);
        const auto entity=cache.available?anchorNow().entity:0;
        if(entity&&!(u.flagsKnown&&(u.flags&mod::jobs::FlagsAway)))s.porter=mod::godmode::porter(*sampler,entity);
        const auto& at=cache.local.position;s.at={at[0],at[2],at[1]};   // game axes
        if(p){const auto* base=run->base();const auto& start=base?mod::jobs::middle(*base):run->job().start.at;const double a=double(now/100%8)*0.785398;s.seconds=p->back;   // not all on one spot
            s.start={start.x+3*std::cos(a),start.z+3*std::sin(a),start.y};}
        const float blood=s.porter?s.porter->blood:0;const auto step=jobBack.step(s,now);
        if(step.word&&!(godApi->word&&godApi->word(s.porter->params+mod::godmode::FlagWord,*step.word)))noteLimited("jobback-word",10000,"JOBBACK the flags were not written");
        if(jobBack.left(now)){if(godApi->letGo)godApi->letGo(entity);if(godApi->release)godApi->release(entity);}
        if(step.fill&&godApi->blood)godApi->blood(s.porter->life,s.porter->full);
        if(step.move){mod::puppet::Transform t;t.position=*step.move;t.position[2]=jobGround(*step.move)+0.3;t.rotation=mod::puppet::turned(0);
            if(const auto goal=run?run->target():std::nullopt)t.rotation=mod::puppet::turned(std::atan2(goal->second.x-t.position[0],goal->second.z-t.position[1]));
            if(!movePorter(t,true))noteLimited("jobback-move",10000,"JOBBACK he could not be moved");else{cameraBehind(&t.rotation);behindAt=now+300;}}
        if(step.out){std::ostringstream o;o<<"JOBBACK out (blood "<<blood<<") at "<<s.at[0]<<" "<<s.at[1]<<" "<<s.at[2]<<": back in "<<s.seconds<<" s\n";note(o.str().c_str());
            jobGlue->knockedOut(shotLast(now));}
        if(step.back){note("JOBBACK plays on\n");shotBack(now);}
    }
    // The run is on: whoever has a base is set down in it, once, his face to the middle of it all.
    void Runtime::tickJobBase(uint64_t now){
        const auto* run=jobGlue?jobGlue->runner():nullptr;const auto* base=run&&run->state()==mod::jobs::State::Running?run->base():nullptr;(void)now;
        // Who plays with him is told in the first moments; whose side he is on follows from it, so it is waited for, and once more looked at.
        if(!base)return;
        const bool again=jobBaseRun==jobGlue->serial();if(run->elapsed()<1500||(again&&(base->id==jobBaseId||run->elapsed()>12000))||!inWorldNow()||!anchorNow().entity)return;
        jobBaseRun=jobGlue->serial();jobBaseId=base->id;
        const auto at=mod::jobs::middle(*base);const auto& to=run->job().start.at;unsigned n=0;for(const auto id:run->players())n+=id<config.playerId;
        const double turn=double(n)*2.399963,wide=std::min(4.,base->circle?base->radius*.6:4.),yaw=std::atan2(to.x-at.x,to.z-at.z);   // each a place of his own
        mod::puppet::Transform t;t.position={at.x+wide*std::cos(turn),at.z+wide*std::sin(turn),at.y};t.position[2]=jobGround(t.position)+.3;t.rotation=mod::puppet::turned(yaw);cameraBehind(&t.rotation);behindAt=mod::nowMs()+300;
        note((std::string("JOBBASE ")+base->id+(movePorter(t,true)?": he begins there\n":": he could not be moved\n")).c_str());
        jobSay("This is your base. You cannot be hurt in it.");}
    // Where a thing of a job really stands: the ground here when the job's height is a little under or over it (another game, a
    // height typed or rounded). Live jm3: crates 1 m under it fell out of the world. A roof well above the place is not its ground.
    double Runtime::jobGround(const std::array<double,3>& at){
        const auto g=groundUnder(at[0],at[1],at[2]);return g.found&&std::fabs(g.z-at[2])<4?double(g.z):at[2];}
    // The crates he begins with, once they lie there: onto his back with the game's own request (vehicleload.h), as far as they fit. Said
    // once: how many lie beside him.
    void Runtime::jobGivenOn(const std::vector<mod::cargoset::Piece>& pieces,uint64_t manager,uint64_t porter,uint64_t now){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!jobOntoBackTried){jobOntoBackTried=true;try{jobOntoBack=std::make_shared<mod::vehicleload::Native>(mod::vehicleload::nativeLoad(*sampler));}catch(const std::exception& e){note((std::string("JOBGIVEN they stay on the ground: ")+e.what()+"\n").c_str());}}
#endif
        unsigned all=0,on=0,waiting=0;
        for(auto& p:pieces){if(p.id[0]!='+')continue;
            ++all;if(p.carried){++on;continue;}
            const auto asked=jobGiven.asked.find(p.id);if(!p.there){waiting+=asked==jobGiven.asked.end();continue;}
            if(asked!=jobGiven.asked.end()){waiting+=now<asked->second+3000;continue;}
            jobGiven.asked[p.id]=0;const auto back=jobOntoBack?mod::vehicleload::back(*sampler,porter):std::nullopt;
            if(!back||!jobOntoBack->fits(mod::vehicleload::recordAddress(manager,p.index),back->slot)){note(("JOBGIVEN "+p.id+(back?" does not fit on his back\n":" stays on the ground\n")).c_str());continue;}
            jobOntoBack->queue(mod::vehicleload::request(p.index,back->carrier,mod::vehicleload::BackSlot));jobGiven.asked[p.id]=now;++waiting;note(("JOBGIVEN "+p.id+" onto his back (record "+std::to_string(p.index)+")\n").c_str());}
        if(jobGiven.told||!all||waiting)return;
        jobGiven.told=true;note(("JOBGIVEN "+std::to_string(on)+" of "+std::to_string(all)+" on his back\n").c_str());
        if(on<all)jobSay(on?std::to_string(all-on)+" of your "+std::to_string(all)+" crates do not fit on your back. They lie beside you.":"Your crates lie beside you.");}
    // Where a record is, and whether he has it with him: on his back, or on a vehicle he has driven in this run or a cart, with him beside it.
    std::optional<mod::jobcrates::Place> Runtime::jobCrateAt(const mod::cargo::Record& r,bool onBack,const std::array<double,3>& me){
        using mod::jobcrates::Place;const auto far=[](const std::array<double,3>& a,const std::array<double,3>& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);};
        const auto on=[&](const std::array<double,3>& at){return Place{at,far(at,me)<=mod::jobcrates::BesideMetres};};
        if(onBack)return Place{me,true};
        if(mod::cargo::location(r)==mod::cargo::InWorld)return Place{r.position,false};
        if(r.carrier==mod::vehicleload::TruckCarrier||r.carrier==mod::vehicleload::BikeCarrier){if(const auto i=jobRides.find(r.carrierId);i!=jobRides.end())return on(i->second.at);}
        else if(r.carrier==mod::vehicleload::CartCarrier)for(auto& c:mod::vehicleload::readCarriers(*sampler,sampler->base))if(c.id==r.carrierId&&c.type==r.carrier&&c.placed)return on(c.at);
        return Place{r.position,false};}
    // How much of what is in a crate is unharmed: its condition now, of what the game gives that item (read from any crate of the kind that is here; 1: not known yet).
    double Runtime::jobCrateLife(uint32_t hash,float contents){
        const auto i=jobCrateFull.find(hash);return i==jobCrateFull.end()||!i->second||!std::isfinite(contents)?1:std::clamp(double(contents)/i->second,0.,1.);}
    // The vehicle he drives now is one of this run's, by its carrier; those he got off are where they were left, or where somebody has taken them.
    void Runtime::jobRidesNow(){
        if(!localVehicle.riding)jobRiding=0;
        else if(localVehicle.entity&&localVehicle.entity!=jobRiding){jobRiding=localVehicle.entity;
            if(const auto c=mod::vehicleload::ridden(mod::vehicleload::Dest::Vehicle,mod::vehicleload::entityCarriers(*sampler,localVehicle.entity),mod::vehicleload::readCarriers(*sampler,sampler->base)))jobRides[c->id]={localVehicle.entity,localVehicle.position};}
        for(auto& [id,r]:jobRides){std::array<double,3> at{};
            if(localVehicle.riding&&localVehicle.entity==r.entity)r.at=localVehicle.position;
            else if(sampler->read(r.entity+mod::game::Entity::Position,at.data(),24)&&std::isfinite(at[0]+at[1]+at[2])&&std::hypot(at[0]-r.at[0],at[1]-r.at[1],at[2]-r.at[2])<=50)r.at=at;}}   // (what is not where it was a moment ago is no longer that vehicle)
    // What a save written now is to leave out (jobsaves.h): what this game made for the run, and the run's crates that others made.
    void Runtime::jobSavesNow(const std::vector<mod::cargo::Record>& table){
        std::set<uint32_t> own;for(auto i:jobCargoSet.records())own.insert(i);for(auto i:jobGearSet.records())own.insert(i);
        std::set<uint64_t> handles;if(jobCargoShared&&caseCore&&caseCore->runKnown())for(auto& [number,c]:caseCore->crates())if(c.slot)handles.insert(c.slot);
        std::vector<mod::jobsaves::Kept::One> all;for(auto& r:table)if(own.count(r.index)||handles.count(r.slot))all.push_back({r.index,r.slot});
        mod::jobsaves::kept().now(all);}
    // The loaded run's own cargo: made at its places once the run is under way, followed, and taken away when the run is over. Everybody in the run shares it, by its
    // number (jobcrates.h: which game makes which crate, and what the runner is told: jobCargo). Arms and gear: every game makes its own, which the others never hear of
    // (jobGearSet; the case ledger leaves it out, mod_runtime_cases.cpp).
    void Runtime::tickJobCargo(uint64_t now){
        if(now<jobCargoAt+500||!sampler)return;
        jobCargoAt=now;
        using mod::jobcrates::Books;
        const mod::jobs::Job* job=nullptr;bool began=true,shared=false,draft=false,counting=false;uint64_t run=0;   // began: he started this run; shared: somebody else is in it, or may be
        const auto any=[](const mod::jobs::Job& j){return mod::jobs::ownCargo(j)||mod::jobs::gearOf(j)||mod::jobs::givenOf(j);};bool settled=true;   // settled: he stands where he begins (a side goes to its base first)
        if(jobGlue&&jobGlue->runner()){using S=mod::jobs::State;const auto& r=*jobGlue->runner();const auto st=r.state();
            if((st==S::Held||st==S::Running||st==S::Suspended)&&any(r.job())){job=&r.job();settled=!r.sides()||(st!=S::Held&&r.elapsed()>2500);}
            run=jobGlue->serial();began=jobGlue->mayHost()&&!r.isLate();counting=st==S::Held;shared=!began||counting||r.others();}   // counted down: who comes along is heard of once it runs, and the crates are to be known by then
        if(!job&&flyShowsAll()&&any(editor->draft())){job=&editor->draft();draft=began=true;shared=false;run=0;}   // looked at while it is built
        if(job&&run!=jobCargoRun){if(jobCargoSet.idle()&&jobGearSet.idle()){jobCargoRun=run;jobCargoShared=false;jobCrates.clear();jobCrateSaid.clear();jobRides.clear();jobRiding=0;}else job=nullptr;}   // the last run's goes first
        if(job&&shared)jobCargoShared=true;   // the case ledger has them for everyone in this run (mod_runtime_cases.cpp)
        if(!job||draft)jobCargo.reset();
        if(!job||draft)jobGiven.on=false;
        if(const auto st=mod::jobsaves::stats();st.saves!=jobSavesSeen){jobSavesSeen=st.saves;if(st.leftOut)note(("JOBSAVES a save was written without "+std::to_string(st.leftOut)+" of the job's crates\n").c_str());}
        if(!job&&jobCargoSet.idle()&&jobGearSet.idle()){if(mod::jobsaves::kept().size())mod::jobsaves::kept().now({});return;}
        if(!inWorldNow()&&!flyEditing){jobCargoAway=true;return;}
        if(!jobSavesTried)jobSavesPatch();   // without a server of its own it was not put in at the start (somebody who plays a job alone)
        const auto anchor=anchorNow();uint64_t manager=0;
        if(!anchor.entity||!cargoManagerSlot||!sampler->read(cargoManagerSlot,&manager,8)||!manager)return;
        if(!cargoCreate||!cargoDelete){if(!jobCargoNoted){jobCargoNoted=true;note("JOBCARGO cargo cannot be made in this game build\n");}return;}
        const auto& table=cargoSnap.take(*sampler,manager,cargoManagerVtable,now,mod::activeTimers().cargoFullScanMs);
        const auto carried=mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager);
        if(table.empty()||!carried)return;
        std::vector<mod::cargoset::Want> wants,gear;
        const auto held=draft&&editor->dragging()?editor->selected():std::vector<std::string>();   // away until it is let go
        unsigned number=0;   // of a crate, among all of the job's: the same in every game
        if(job)for(auto& o:job->objects)if(const auto* k=mod::cargokinds::find(o.cargo)){const auto& p=o.spawn.at;number+=!k->own();
            if(std::find(held.begin(),held.end(),o.id)!=held.end())continue;
            if(!k->own()){wants.push_back({o.id,k->hash,{p.x,p.z,p.y}});if(!draft)wants.back().number=number;continue;}
            const unsigned n=std::max(1u,o.spawn.count);const double round=n>1?.45+.16*n:0;   // several lie in a ring
            for(unsigned i=0;i<n;++i){const double a=6.28318530718*i/n;gear.push_back({i?o.id+"#"+std::to_string(i+1):o.id,k->hash,{p.x+std::sin(a)*round,p.z+std::cos(a)*round,p.y},o.back});}}
        const bool given=job&&!draft&&mod::jobs::givenOf(*job);
        if(given&&!jobGiven.on&&settled){jobGiven=JobGiven();jobGiven.on=true;jobGiven.at=anchor.pose.position;jobGiven.yaw=std::atan2(double(anchor.pose.rotation[3]),double(anchor.pose.rotation[4]));jobGiven.since=now;}
        if(given&&jobGiven.on){unsigned i=0;for(auto& g:job->start.give)if(const auto* k=mod::cargokinds::find(g.item))for(unsigned n=0;n<g.count;++n,++i)gear.push_back({"+"+std::to_string(i+1),k->hash,mod::cargoset::around(jobGiven.at,jobGiven.yaw,i),5,true});}
        std::set<uint32_t> own;for(auto& w:wants)own.insert(w.hash);for(auto& w:gear)own.insert(w.hash);
        std::vector<mod::jobs::Sample::Piece> pieces;auto point=[](const std::array<double,3>& p){return mod::jobs::Point{p[0],p[2],p[1]};};
        std::set<uint32_t> with;for(auto& c:*carried)with.insert(c.index);
        std::vector<mod::cargoset::Seen> seen;for(auto& r:table)seen.push_back({r.index,r.hash,mod::cargo::location(r)==mod::cargo::InWorld,with.count(r.index)>0,r.position,r.slot});
        // Back in the world: when a save was loaded meanwhile, it holds none of the run's (jobsaves.h). They are laid out again, and what he began with is given to him again where he is now.
        if(jobCargoAway){jobCargoAway=false;
            auto gone=jobCargoSet.loaded(seen);const auto gear2=jobGearSet.loaded(seen);gone.insert(gone.end(),gear2.begin(),gear2.end());
            if(!gone.empty())note(("JOBCARGO "+std::to_string(gone.size())+" of the job's are not in the save that was loaded: they come again\n").c_str());
            if(std::any_of(gone.begin(),gone.end(),[](const std::string& id){return id[0]=='+';})){jobGiven=JobGiven();return;}}
        jobSavesNow(table);
        for(auto& r:table)if(r.def&&!jobCrateFull.count(r.hash)&&(own.count(r.hash))){uint32_t full=0;if(sampler->read(r.def+mod::game::DSGameBaggageListItem::DurabilityOfContents,&full,4))jobCrateFull[r.hash]=full;}
        const auto eye=flyEditing?flycamView.at:anchor.pose.position;
        const auto create=[&](const mod::cargoset::Want& w){mod::puppet::Transform t;t.position=w.at;t.position[2]=jobGround(w.at)+0.3;t.rotation={1,0,0,0,1,0,0,0,1};cargoCreate(w.hash,t);};
        if(!gear.empty()||!jobGearSet.idle()){const auto step=jobGearSet.step(gear,job!=nullptr,seen,eye,now);
            for(auto i:step.remove){cargoDelete(i);note(("JOBGEAR record "+std::to_string(i)+" taken away\n").c_str());}
            for(auto& w:step.make){create(w);note(("JOBGEAR "+w.id+" asked for\n").c_str());}
            for(auto& f:step.found)note(("JOBGEAR "+f.id+" is there\n").c_str());
            bool gone=false;for(auto& id:step.lost){note(("JOBGEAR "+id+" is used up or gone\n").c_str());gone|=id[0]=='+';}
            if(gone&&job)jobSay("One of your crates is gone. Another one lies where you began.");
            if(given){jobGivenOn(step.pieces,manager,anchor.entity,now);for(auto& p:step.pieces)if(p.id[0]=='+'){pieces.push_back({point(p.at),p.there,p.carried,true});if(p.there)for(auto& r:table)if(r.index==p.index)pieces.back().life=jobCrateLife(r.hash,r.life[1]);}}}
        if(wants.empty()&&jobCargoSet.idle()){if(given)jobCargo=pieces;return;}
        const auto books=!jobCargoShared||!caseCore||!caseCore->sharing()?Books::Own:caseCore->runKnown()?Books::Known:Books::Asked;
        const auto ledger=books==Books::Known?caseCore->crates():mod::jobcrates::Ledger{};
        if(job&&!draft){std::vector<mod::jobcrates::Other> others;for(auto& [id,at]:jobGlue->runner()->beside())others.push_back({id,{at.x,at.z,at.y}});
            jobCrates.turns(books,began,wants,ledger,eye,others,jobGlue->host(),now,counting);jobRidesNow();}
        const auto step=jobCargoSet.step(wants,job!=nullptr,seen,eye,now);
        for(auto i:step.remove){cargoDelete(i);note(("JOBCARGO record "+std::to_string(i)+" taken away\n").c_str());}
        for(auto& w:step.make){create(w);note(("JOBCARGO "+w.id+" asked for\n").c_str());}
        for(auto& f:step.lift)for(auto& r:table)if(r.index==f.index){const bool up=moveCargo(r.index,r.slot,{f.at[0],f.at[1],jobGround(f.at)+0.3});note(("JOBCARGO "+f.id+" fell through the ground: "+(up?"back at its place":"cannot be put back")+"\n").c_str());}
        // Where each lies: when it comes, and again when it has come to rest somewhere else.
        for(auto& f:step.pieces)if(f.there&&!f.carried){auto& l=jobCargoLies[f.id];const double moved=std::hypot(f.at[0]-l.said[0],f.at[1]-l.said[1],f.at[2]-l.said[2]),still=std::hypot(f.at[0]-l.last[0],f.at[1]-l.last[1],f.at[2]-l.last[2]);l.last=f.at;
            if(moved>0.3&&still<0.05){l.said=f.at;char b[160];std::snprintf(b,sizeof b,"JOBCARGO %s lies at %.2f %.2f %.2f\n",f.id.c_str(),f.at[0],f.at[1],f.at[2]);note(b);}}
        for(auto& id:step.lost)note(("JOBCARGO "+id+" is lost\n").c_str());
        if(!job||draft)return;
        const auto crates=jobCrates.pieces(books,wants,step.pieces,ledger,[&](uint32_t index,uint64_t handle)->std::optional<mod::jobcrates::Place>{
            for(auto& r:table)if(handle?r.slot==handle:r.index==index){auto p=jobCrateAt(r,with.count(r.index)>0,anchor.pose.position);if(p)p->life=jobCrateLife(r.hash,r.life[1]);return p;}
            return std::nullopt;},[&](uint32_t hash,float contents){return jobCrateLife(hash,contents);});
        for(auto& p:crates)if(auto& was=jobCrateSaid.emplace(p.number,1.).first->second;std::fabs(was-p.life)>=.05||(p.life<1&&was>=1)){was=p.life;char b[96];std::snprintf(b,sizeof b,"JOBCARGO crate %u: %.1f percent of it is unharmed\n",p.number,p.life*100);note(b);}
        unsigned there=0,mine=0,theirs=0;for(auto& p:crates){there+=p.there&&!p.others;mine+=p.carried;theirs+=p.others;pieces.push_back(p);}
        const std::string line="JOBCARGO "+std::to_string(there)+" of "+std::to_string(wants.size())+" there, "+std::to_string(mine)+" carried"+(theirs?", "+std::to_string(theirs)+" with others":std::string())+"\n";
        if(line!=jobCargoLine){jobCargoLine=line;note(line.c_str());}
        jobCargo=pieces;
    }
    // The loaded run's vehicles, in every player's game its own: the game's online-vehicle request (parked.h) and the promotion that
    // gives it a body, once the run is under way and he is near. Taken away when the run is over and he is out of it.
    void Runtime::tickJobVehicles(uint64_t now){
        if(now<jobVehicleAt+500||!sampler)return;
        jobVehicleAt=now;
        const mod::jobs::Job* job=nullptr;uint64_t run=0;
        if(jobGlue&&jobGlue->runner()){using S=mod::jobs::State;const auto& r=*jobGlue->runner();const auto st=r.state();
            if((st==S::Held||st==S::Running||st==S::Suspended)&&mod::jobs::vehiclesOf(r.job())){job=&r.job();run=jobGlue->serial();}}
        const bool draft=!job&&flyShowsAll()&&mod::jobs::vehiclesOf(editor->draft());if(draft)job=&editor->draft();   // looked at while it is built
        const auto held=draft&&editor->dragging()?editor->selected():std::vector<std::string>();
        auto stamp=[&](const mod::jobs::Object& o){if(!draft)return run;
            std::ostringstream s;s<<o.vehicle<<' '<<o.spawn.at.x<<' '<<o.spawn.at.y<<' '<<o.spawn.at.z<<' '<<o.yaw;return uint64_t(std::hash<std::string>{}(s.str()))|uint64_t(1)<<63;};   // moved or turned: another
        const bool sweep=config.jobs&&!jobVehicleNoted&&now>=jobVehicleSweepAt+5000;
        if((!job&&jobVehicles.empty()&&!sweep)||(!inWorldNow()&&!flyEditing))return;
        const auto anchor=anchorNow();if(!anchor.entity)return;
        if(!debugVehicles){if(jobVehicleNoted)return;
#ifdef MOD_FAKE_NETWORK
            debugVehicles=fakeParkedApi();
#else
            try{debugVehicles=mod::parked::nativeApi(*sampler);}catch(const std::exception& e){jobVehicleNoted=true;note((std::string("JOBVEHICLE unavailable: ")+e.what()+"\n").c_str());return;}
#endif
        }
        const bool world=jobVehiclePorter!=anchor.entity;if(world){jobVehiclePorter=anchor.entity;jobVehicles.clear();}   // another world
        const auto copies=debugVehicles->copies();mod::vehicle::Reader reader(*sampler);const auto riding=reader.read(mod::nowUs());
        if((sweep||world)&&riding.available){   // what a save kept of a job, and what stood there before this world came again
            jobVehicleSweepAt=now;std::set<std::string> mine;for(auto& v:jobVehicles)mine.insert(v.second.id);
            for(auto& id:mod::parked::leftOver(copies,mine,riding.riding?riding.vehicle:0))if(debugVehicles->remove(id))note(("JOBVEHICLE "+id+" is of no run any more: taken away\n").c_str());}
        for(auto it=jobVehicles.begin();it!=jobVehicles.end();){auto& v=it->second;const auto c=copies.find(v.id);v.entity=c==copies.end()?0:c->second.entity;
            if(c!=copies.end()&&c->second.entity&&!v.there){v.there=true;note(("JOBVEHICLE "+it->first+" stands there as "+v.id+"\n").c_str());}
            bool stays=false;if(job)for(auto& o:job->objects)stays|=o.id==it->first&&!o.vehicle.empty()&&v.run==stamp(o)&&std::find(held.begin(),held.end(),o.id)==held.end();
            if(stays){++it;continue;}
            if(c==copies.end()){if(!v.there&&now<v.at+mod::parked::AppearMs){++it;continue;}it=jobVehicles.erase(it);continue;}   // gone, or never came
            if(!riding.available||riding.riding){++it;continue;}   // never from under him
            if(debugVehicles->remove(v.id)){note(("JOBVEHICLE "+it->first+" taken away\n").c_str());it=jobVehicles.erase(it);}else ++it;}
        if(!job)return;
        for(auto& o:job->objects){const auto* k=mod::vehiclekinds::find(o.vehicle);if(!k||jobVehicles.count(o.id)||std::find(held.begin(),held.end(),o.id)!=held.end())continue;
            const auto& p=o.spawn.at;const auto& me=flyEditing?flycamView.at:anchor.pose.position;if(std::hypot(p.x-me[0],p.z-me[1])>300)continue;
            const double ground=jobGround({p.x,p.z,p.y});double ahead=0,right=0;
            if(draft){const double a=o.yaw*3.14159265358979/180,s=std::sin(a),c=std::cos(a),r=1.2;   // while it is built nothing lets it drop on its wheels: it is set down as the ground lies there
                const auto rise=[&](double x,double y){const auto to=groundUnder(p.x+x*r,p.z+y*r,ground),from=groundUnder(p.x-x*r,p.z-y*r,ground);return to.found&&from.found&&std::fabs(to.z-ground)<r&&std::fabs(from.z-ground)<r?(double(to.z)-double(from.z))/(2*r):0.;};
                ahead=rise(s,c);right=rise(c,-s);}
            mod::parked::Vehicle v;v.id="yjob-"+std::to_string(std::hash<std::string>{}(mod::runStamp())%1000000)+"-"+std::to_string(++jobVehicleSerial);
            v.kind=k->kind;v.area=gameArea;v.at.position={p.x,p.z,ground+(draft?.02:.5)};v.at.rotation=mod::parked::standing(o.yaw,ahead,right);
            std::set<uint64_t> before;if(debugVehicles->unitActors)for(auto& u:debugVehicles->unitActors(v.kind))before.insert(u.actor);
            const bool asked=debugVehicles->spawn(v);note(("JOBVEHICLE "+o.id+" "+o.vehicle+(asked?" asked for as ":" refused as ")+v.id+"\n").c_str());
            jobVehicles[o.id]={v.id,now,stamp(o),false};
            if(asked){if(vehicleBodyPorter!=anchor.entity)vehicleBodyRequests.clear();
                vehicleBodyPorter=anchor.entity;vehicleBodyRequests.push_back({mod::vehiclebody::Probe(v,std::move(before),now),false,true});}
            break;}   // one a step
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
