// The editor's free camera, research probe (flycam.h). Lab only: puppet_probe and the command file puppet.flycam.
#include "runtime.h"
#include "runtime_headers.h"
#include "assets.h"
#include "buildkinds.h"
#include "scenejob.h"
#include "cargokinds.h"
#include "vehiclekinds.h"
#include "skykinds.h"
#include "environment.h"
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
bool flycamAllowed(Runtime& r){return r.inWorldNow()&&!(r.cache.local.flags&(ds::PrivateRoom|ds::Down|ds::Caught|ds::Passenger))&&!r.spectating();}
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
            const auto g=groundUnder(p[0],p[1],p[2]);o<<" sam_ground "<<(g.found?std::to_string(g.z):std::string("none"));
        }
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
    void Runtime::flycamPin(uint64_t now){
        if(!flycamPinning)return;
        const bool flying=flycamCamera&&flycamCamera->held();
        if(!inWorldNow()||(cache.local.flags&(ds::Down|ds::Caught|ds::Passenger))){flycamPinning=false;note("FLYCAM sam no longer held: not in play\n");return;}
        const auto anchor=anchorNow();
        if(!anchor.pose.available)return;
        const auto& p=anchor.pose.position;const auto& q=flycamSamT.position;
        if(std::hypot(p[0]-q[0],p[1]-q[1],p[2]-q[2])>0.3&&movePorter(flycamSamT,false))++flycamPins;
        if(!flying&&!flycamObserving){
            const auto g=groundUnder(q[0],q[1],q[2]);
            const bool back=g.found&&std::fabs(g.z-q[2])<3;
            if(back||now-flycamReleaseFrom>=20000){flycamPinning=false;
                note(("FLYCAM sam released: "+std::string(back?"the ground under him is back":"no ground after 20 s")+" after "+std::to_string(now-flycamReleaseFrom)+" ms, pins "+std::to_string(flycamPins)+"\n").c_str());}
        }
    }
    bool Runtime::flycamStart(const std::optional<mod::flycam::View>& from,std::string& why){
        if(!flycamAllowed(*this)){why="not in play";return false;}
            if(!flycamApis.stack.available()){why="no camera stack";return false;}
            auto anchor=anchorNow();
            if(!anchor.entity||!anchor.pose.available){why="no porter";return false;}
            // Start from the view shown now (the top camera's pose), else 6 m behind and 3 m above Sam.
            std::optional<mod::flycam::View> start=from;
            if(!start)
            if(const uint64_t player=flycamApis.stack.player(anchor.entity))
                if(auto st=flycamApis.stack.stack(player);st&&!st->empty()&&st->back()){
                    const auto p=flycamApis.stack.read(st->back());
                    if(p.available){mod::puppet::Transform t;t.position=p.position;t.rotation=p.rotation;start=mod::flycam::viewOf(t);}}
            if(!start){mod::flycam::View v;v.at=anchor.pose.position;v.at[2]+=3;v.pitch=0.3;start=v;}
            flycamView=*start;flycamSamAt=anchor.pose.position;flycamFrames=0;
            flycamSamT.position=anchor.pose.position;flycamSamT.rotation=anchor.pose.rotation;flycamPins=0;
            const auto t=mod::flycam::transform(flycamView);
            if(!t){why="the start view is not finite";return false;}
            flycamCamera=std::make_unique<mod::spectate::PushedCamera>(flycamApis.stack,[this](const std::string& row){note(("FLYCAM "+row).c_str());});
            if(!flycamCamera->push(anchor.entity,*t,why)){flycamCamera.reset();return false;}
            if(flycamInput.take&&flycamInput.take())flycamInputHeld=true;
            flycamLastFrame=mod::nowMs();flycamStatus("started");return true;
    }
    void Runtime::tickFlycam(uint64_t now){
        flycamPin(now);
        if(!config.puppetProbe||!sampler||flycamCommand.empty())return;
        const bool flying=flycamCamera&&flycamCamera->held();
        // The job played from the air begins once Sam stands at its start.
        if(flyPlay&&!flying&&!flycamPinning){flyPlay=false;if(editor)strandboxEdit("dry",now);}
        if(!flying&&!flyWanted&&!commandWaiting(flycamCommand))return;   // (the hold on Sam ran above)
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!flycamTried){
            auto* sp=&*sampler;
            if(!flycamJob.ready([this,sp]{
                FlycamApis a;
                try{a.stack=mod::spectate::nativeStackApi(*sp,[this]{return gameGate.thread()==currentThread();});}catch(const std::exception& e){a.why+=std::string("stack: ")+e.what()+"; ";}
                try{a.observer=mod::flycam::nativeObserver(*sp);}catch(const std::exception& e){a.why+=std::string("observer: ")+e.what()+"; ";}
                try{a.cast=mod::groundz::native(*sp);}catch(const std::exception& e){a.why+=std::string("ray: ")+e.what()+"; ";}
                return a;}))return;
            flycamTried=true;flycamApis=flycamJob.job.get();
            note(("FLYCAM ready: stack "+std::string(flycamApis.stack.available()?"yes":"no")+", observer "+(flycamApis.observer.available()?"yes":"no")+", ray "+(flycamApis.cast?"yes":"no")+(flycamApis.why.empty()?"":" ("+flycamApis.why+")")+"\n").c_str());
            flycamInput=mod::spectate::nativeInput();
        }
#else
        flycamTried=true;
#endif
        const bool allowed=flycamAllowed(*this);
        if(flying){
            if(!allowed){flycamStop("the game is not in play (menu, event, room, down, caught, riding or watching)");return;}
            switch(flycamCamera->where()){
                case mod::spectate::PushedCamera::Where::Gone:flycamStop("the camera left the stack");return;
                case mod::spectate::PushedCamera::Where::Covered:flycamStop("the game pushed its own camera over it");return;
                default:break;}
            if(flyEditing){flyTick(now);if(!flyEditing||!commandWaiting(flycamCommand))return;}   // a test's status line is answered in flight too
            else if(flycamEscEdge.pressed(rawKeyDown(0x1b),now)){flycamStop("Esc");return;}
            if(flycamInput.poll){}   // the frame drains the mouse; Esc held back from the game is read above
            if(flycamObserving)flycamApis.observer.set(flycamView.at);
            if(now-flycamLastStatus>=1000){flycamLastStatus=now;flycamStatus("flying");}
        }
        if(flyWanted){flyWanted=false;flyOpen();return;}
        if(!commandWaiting(flycamCommand))return;
        const auto text=takeCommand(flycamCommand);
        const auto c=mod::flycam::parse(text,mod::runStamp());
        using K=mod::flycam::Command::Kind;
        if(c.kind==K::None){note("FLYCAM ignored a malformed or foreign line\n");return;}
        if(c.kind==K::Status){flycamStatus("status");return;}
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
    void Runtime::flycamFrame(){
        if(!flycamCamera||!flycamCamera->held())return;
        const uint64_t now=mod::nowMs();
        const double dt=flycamLastFrame&&now>flycamLastFrame?double(now-flycamLastFrame)/1000.0:0;flycamLastFrame=now;
        mod::flycam::Input in;
        if(flycamInput.poll){const auto s=flycamInput.poll();in.mouseDx=s.mouseDx;in.mouseDy=s.mouseDy;}
        auto key=[](unsigned vk){return rawKeyDown(vk)?1.0:0.0;};
        in.forward=key('W')-key('S');in.right=key('D')-key('A');in.up=key('E')-key('Q');
        in.fast=rawKeyDown(0x10);in.slow=rawKeyDown(0x11);
        if(flyEditing){
            if(flyReturn!=FlyReturn::No||flyWriting)in=mod::flycam::Input();   // on the way back: the view waits at Sam's place
            else{const auto pad=flyPad();
                auto stick=[](int16_t v){const double x=v/32767.0,d=0.18;return std::fabs(x)<d?0.0:(x>0?x-d:x+d)/(1-d);};
                in.forward=std::clamp(in.forward+stick(pad.ly),-1.0,1.0);in.right=std::clamp(in.right+stick(pad.lx),-1.0,1.0);
                in.up=std::clamp(in.up+(pad.rightTrigger-pad.leftTrigger)/255.0,-1.0,1.0);if(pad.buttons&0x80)in.fast=true;   // the right stick pressed: fast
                constexpr double TurnPerSecond=2.2;   // radians, a stick held fully
                in.mouseDx+=int32_t(stick(pad.rx)*TurnPerSecond*std::min(dt,mod::flycam::MaxStep)/mod::flycam::MouseRadians);
                in.mouseDy-=int32_t(stick(pad.ry)*TurnPerSecond*std::min(dt,mod::flycam::MaxStep)/mod::flycam::MouseRadians);}}
        flycamView=mod::flycam::step(flycamView,in,dt);
        if(const auto t=mod::flycam::transform(flycamView))if(flycamCamera->write(*t)){++flycamFrames;if(flyEditing)flyCamera(*t);}
    }
    // ---- Strandbox from the air ------------------------------------------------------------------------------------------
    namespace {
    mod::flyedit::Point worldPoint(const mod::flycam::Vec3& g){return {g[0],g[2],g[1]};}   // the game's z up to y up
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
    void Runtime::flyOpen(){
        if(!editor||!editor->active()){note("STRANDBOX not flying: no draft is open\n");return;}
        std::string why;
        if(cache.local.flags&ds::Vehicle)why="get off the vehicle first";
        else if(!flycamApis.cast)why="the ground cannot be read in this game build";
        else if(!flycamApis.observer.available())why="the world cannot follow the camera in this game build";
        if(!why.empty()||!flycamStart(flyResume,why)){strandboxSay("cannot leave Sam now: "+why);strandboxShow();return;}
        flyResume.reset();flyReturn=FlyReturn::No;flyEditing=true;flyBlood.reset();flyBloodAt=0;
        if(!flyHand){std::vector<mod::flyedit::Item> items{{"checkpoint","Checkpoint","The job"},{"finish","Delivery point","The job"},{"area","Area","The job"},{"message","Message","The job"},{"start","Start of the job","The job"}};
            items.push_back({"capture","Capture zone","Compete"});
            for(auto& x:std::initializer_list<std::pair<const char*,const char*>>{{"points","Points match"},{"race","Race"},{"hostile","Hostile race"},{"convoy","Play together"}})items.push_back({x.first,x.second,"Compete",true});
            for(auto& c:mod::skykinds::Kinds)items.push_back({c.name,c.title,"Sky"});
            for(auto& c:mod::skykinds::Hours)items.push_back({c.name,c.title,"Sky",true});
            for(auto& c:mod::cargokinds::Kinds)items.push_back({c.name,c.title,"Cargo"});
            for(auto& c:mod::vehiclekinds::Kinds)items.push_back({c.name,c.title,"Vehicles"});
            for(auto& b:mod::buildkinds::Kinds)items.push_back({b.name,b.title,"Structures"});
            for(size_t i=0;i<mod::assets::count();++i){const auto a=mod::assets::at(i);if(a.refused.empty()){const auto t=mod::assets::shown(a.name);items.push_back({a.name,t.title?t.title:a.name,t.shelf});}}
            items.push_back({"patrol","Patrol point","Enemies"});
            static const std::vector<std::string> order{"The job","Compete","Cargo","Vehicles","Structures","Sky","Enemies","BTs","War machines","Bosses"};
            std::stable_sort(items.begin(),items.end(),[&](const auto& a,const auto& b){auto at=[&](const std::string& c){return std::find(order.begin(),order.end(),c)-order.begin();};return at(a.category)<at(b.category);});
            flyHand=std::make_unique<mod::flyedit::Hand>(std::move(items));flyHand->hold("checkpoint");}
        if(!flyLock.take&&sampler)flyLock=mod::dialog::nativeLock(*sampler,0x4d464c59);   // 'MFLY'
        flyLocked=flyLock.take&&flyLock.take();
        flycamPinning=true;flycamReleaseFrom=0;flycamObserver(true);editor->hide();
        note(("STRANDBOX flying"+std::string(flyLocked?"":" (the controls could not be locked)")+"\n").c_str());
    }
    // The flight is over, whatever ended it.
    void Runtime::flyEnd(){
        if(!flyEditing)return;
        flyWrite(false);flySave();
        flyEditing=false;flyReturn=FlyReturn::No;mod::overlay::publish(nullptr);
        if(flyHand&&editor)for(auto& l:flyHand->stop())editor->apply(l,{},mod::nowMs());
        if(flyLocked&&flyLock.give)flyLock.give();
        flyLocked=false;flyAim={};flySay.clear();
    }
    // Back to Sam, or to the job's start to play it: the world is loaded there first, so nobody falls and no loading screen comes.
    void Runtime::flyBack(FlyReturn to){
        flyReturn=to;flyReturnFrom=mod::nowMs();
        if(to==FlyReturn::Play){flyResume=flycamView;
            const auto& at=editor->draft().start.at;flycamSamT.position={at.x,at.z,at.y};flycamSamAt=flycamSamT.position;}
        const auto& p=flycamSamT.position;
        const bool farAway=std::hypot(p[0]-flycamView.at[0],p[1]-flycamView.at[1])>FlyNearMetres;
        flySettleMs=farAway?FlySettleMs:0;
        if(farAway||to==FlyReturn::Play){flycamView.at={p[0],p[1]-6,p[2]+4};flycamView.yaw=0;flycamView.pitch=0.4;}
        flycamApis.observer.set(flycamView.at);
    }
    // Writing a name or a message: the keyboard is the text's until Enter (kept) or Esc (left as it was).
    void Runtime::flyWrite(bool on){
        if(on==flyWriting)return;
        flyWriting=on;
        if(on){flyAsks=editor->writing();flyTyped=flyAsks.text;if(editorKeys.take)editorKeys.take();note(("STRANDBOX writing: "+flyAsks.what+"\n").c_str());}
        else{if(editorKeys.give)editorKeys.give();if(flyHand)flyHand->stop();}   // what is still held down counts for nothing
    }
    bool Runtime::flyType(uint64_t now){
        auto presses=editorKeys.presses?editorKeys.presses():std::vector<mod::chat::Press>{};presses.insert(presses.end(),chatScripted.begin(),chatScripted.end());chatScripted.clear();
        using P=mod::chat::Press;
        for(auto& p:presses){
            if(p.kind==P::Char){if(p.ch>=0x20&&p.ch<0x7f&&flyTyped.size()<flyAsks.most)flyTyped+=char(p.ch);}
            else if(p.kind==P::Back){if(!flyTyped.empty())flyTyped.pop_back();}
            else if(p.kind==P::Escape){flyWrite(false);return true;}
            else if(p.kind==P::Enter){const auto r=editor->apply("write "+flyTyped,{},now);note(("STRANDBOX write: "+routeJson(r.line)+"\n").c_str());
                flySay=r.line;flyGood=r.ok;flySayUntil=now+4000;if(r.ok)flyWrite(false);return true;}}
        return false;
    }
    // A job with a name of its own is saved under it whenever he comes down or plays it; the last draft is kept in any case.
    void Runtime::flySave(){
        if(!editor||!editor->active()||editor->draft().name=="New job"||!editor->valid()||editor->revision()==flySaved)return;
        flySaved=editor->revision();strandboxEdit("save",mod::nowMs());
    }
    bool Runtime::flyHurt(uint64_t now){
        if(now<flyBloodAt+250||!sampler)return false;
        flyBloodAt=now;const auto anchor=anchorNow();if(!anchor.entity)return false;
        const auto blood=mod::groupsignals::readGauges(*sampler,mod::testmode::statusComponent(*sampler,sampler->base,anchor.entity)).blood;
        const bool hurt=blood&&flyBlood&&*blood<*flyBlood-0.01f;
        flyBlood=blood;return hurt;
    }
    void Runtime::flyTick(uint64_t now){
        if(!editor||!editor->active()){flycamStop("the draft was closed");return;}
        flyDraw();
        if(flyReturn!=FlyReturn::No){
            const auto& p=flycamSamT.position;const auto g=groundUnder(p[0],p[1],p[2]);
            const bool there=g.found&&std::fabs(g.z-p[2])<5&&now>=flyReturnFrom+flySettleMs;
            if(!there&&now<flyReturnFrom+FlyReturnMs)return;
            const bool play=flyReturn==FlyReturn::Play&&there;
            if(flyReturn==FlyReturn::Play&&!there)strandboxSay("the start of the job did not load: back to Sam");
            if(there)flycamSamT.position[2]=g.z+0.1;
            flycamStop(play?"to play the job":"back to Sam");flyPlay=play;
            return;}
        // Someone hurts him while his player is away: back to him at once, with the reason.
        if(flyHurt(now)){strandboxSay("Sam is being hurt: back to him");note("STRANDBOX Sam lost blood in flight\n");flyBack(FlyReturn::ToSam);return;}
        // Where the middle of the view meets the ground, and what is there.
        const auto a=mod::flycam::aim(flycamApis.cast,flycamView,600);
        flyAim=mod::flyedit::Aim();flyAim.found=a.found;flyAim.from=worldPoint(flycamView.at);
        const auto look=mod::flycam::forward(flycamView);
        const auto beyond=worldPoint({flycamView.at[0]+look[0]*600,flycamView.at[1]+look[1]*600,flycamView.at[2]+look[2]*600});
        flyAim.at=a.found?worldPoint(a.at):beyond;
        mod::scene::Scene s;s.load(editor->things());flyAim.thing=s.pick(flyAim.from,beyond,2);
        // A thing behind the hill is not pointed at.
        if(a.found&&!flyAim.thing.empty()){const auto& t=s.find(flyAim.thing)->at;
            if(std::hypot(t.x-flyAim.from.x,t.y-flyAim.from.y,t.z-flyAim.from.z)>a.distance+15)flyAim.thing.clear();}
        mod::flyedit::Seen seen;seen.chosen=editor->selected().size();
        if(seen.chosen)if(const auto* o=s.find(editor->selected().front())){seen.area=o->kind==mod::scene::Kind::Area||o->kind==mod::scene::Kind::Weather||o->kind==mod::scene::Kind::Finish;seen.size=o->radius;seen.count=o->kind==mod::scene::Kind::Enemy?o->count:0;}
        // Between a place (an area, a checkpoint) and an enemy, whichever is chosen: what the link button would do.
        if(seen.chosen&&!flyAim.thing.empty()){using K=mod::scene::Kind;auto place=[](K x){return x==K::Area||x==K::Checkpoint;};
            const auto* a1=s.find(editor->selected().front());const auto* a2=s.find(flyAim.thing);
            if(a1&&a2&&((place(a1->kind)&&a2->kind==K::Enemy)||(place(a2->kind)&&a1->kind==K::Enemy))){
                const auto& from=place(a1->kind)?a1->id:a2->id;const auto& to=place(a1->kind)?a2->id:a1->id;flyAim.link=mod::flyedit::Link::On;
                for(auto& l:mod::scenejob::links(editor->draft()))if(l.first==from&&l.second==to)flyAim.link=mod::flyedit::Link::Off;}}
        if(flyWriting){flyType(now);return;}
        seen.words=editor->writing().most==mod::jobs::MessageMax?"message":seen.chosen?"name":"name the job";
        uint8_t mouse=0;const auto pad=flyPad(&mouse);auto k=[](unsigned vk){return rawKeyDown(vk);};auto p=[&](uint16_t bit){return (pad.buttons&bit)!=0;};
        const bool typing=chatTyping.load();
        mod::flyedit::Buttons b;
        if(!typing){
            b.act=p(0x1000)||k(0x01)||(mouse&1);b.remove=p(0x4000)||k(0x02)||k(0x2e)||(mouse&2);b.copy=p(0x8000)||k('C');b.leave=p(0x2000)||k(0x1b)||(config.strandboxKey&&k(config.strandboxKey));
            b.left=p(0x100)||k('Z');b.right=p(0x200)||k('X');b.category=p(0x20)||k(0x09);b.next=p(0x8)||k('R');b.prev=p(0x4)||k('F');b.more=p(0x1)||k('T');b.fewer=p(0x2)||k('G');
            b.write=k('N');b.undo=p(0x40)||k(0x08);b.play=p(0x10)||k(0x0d);}
        if(pad.buttons||std::abs(pad.lx)>8000||std::abs(pad.rx)>8000)flyPadUsed=true;else if(k(0x01)||k('W')||k('A')||k('S')||k('D'))flyPadUsed=false;
        auto out=flyHand->step(b,flyAim,seen,now);
        for(auto& l:out.lines){const auto r=editor->apply(l,{},now);
            if(l.rfind("moveto",0)!=0)note(("STRANDBOX "+routeJson(l)+": "+routeJson(r.line)+"\n").c_str());
            if(!r.ok||l=="del"||l=="undo"||l.rfind("link",0)==0){flySay=r.line;flyGood=r.ok;flySayUntil=now+4000;}}
        if(out.write||std::any_of(out.lines.begin(),out.lines.end(),[](auto& l){return l.rfind("put message",0)==0;})){flyWrite(true);return;}
        if(!out.say.empty()){flyGood=false;flySay=out.say;flySayUntil=now+4000;}
        if(out.leave==mod::flyedit::Leave::ToSam)flyBack(FlyReturn::ToSam);
        if(out.leave==mod::flyedit::Leave::Play){
            if(!editor->valid()){flyGood=false;flySay="Not ready to play: "+(editor->errors().empty()?std::string("nothing to do yet"):editor->errors().front());flySayUntil=now+6000;}
            else flyBack(FlyReturn::Play);}
    }
    void Runtime::flyCamera(const mod::puppet::Transform& t){
        mod::overlay::Camera c;c.at=t.position;for(size_t i=0;i<9;++i)c.rotation[i]=t.rotation[i];
        float fov=0;if(sampler&&sampler->read(flycamCamera->camera()+0x3c4,&fov,4)&&fov>10&&fov<150)c.fov=fov;   // CameraEntity::FOV
        mod::overlay::camera(c);
    }
    // What the overlay shows: every thing the job places with its size and name, the line of checkpoints, the hand and the buttons.
    void Runtime::flyDraw(){
        auto s=std::make_shared<mod::overlay::Scene>();
        auto at=[](const mod::flyedit::Point& p){return mod::overlay::Vec3{p.x,p.z,p.y};};   // y up to the game's z up
        constexpr uint32_t Gold=0xff5ad2ff,White=0xffffffff,Blue=0xffffb450,Red=0xff5a5aff,Yellow=0xff40e0ff,Gold2=0xff20a0ff,Sky=0xffe0c080,Green=0xff7ae07a,Orange=0xff3ca0ff;
        const auto things=editor->things();const auto& chosen=editor->selected();
        mod::overlay::Line way;way.color=0x90ffffff;way.width=2;size_t n=0;
        for(auto& o:things){
            using K=mod::scene::Kind;const bool on=std::find(chosen.begin(),chosen.end(),o.id)!=chosen.end(),aimed=flyAim.thing==o.id;
            uint32_t c=o.kind==K::Start?Green:o.kind==K::Checkpoint?White:o.kind==K::Area?(o.asset=="capture"?Gold2:Blue):o.kind==K::Weather?Sky:o.kind==K::Structure?Orange:o.kind==K::Patrol?Orange:o.kind==K::Cargo||o.kind==K::Vehicle?Yellow:o.kind==K::Finish?Green:Red;if(on)c=Gold;
            const float w=on||aimed?4.f:2.f;const auto p=at(o.at);
            if(o.corners.empty())s->rings.push_back({p,std::max(1.5f,o.kind==K::Enemy?std::max(3.f,o.radius):o.radius),c,w});
            else{mod::overlay::Line l;l.color=c;l.width=w;l.closed=true;for(auto& k:o.corners)l.points.push_back({o.at.x+k[0],o.at.z+k[1],o.at.y});s->lines.push_back(l);}
            const double tall=o.kind==K::Area||o.kind==K::Weather?0:o.kind==K::Cargo||o.kind==K::Patrol?1.5:o.kind==K::Enemy?3:o.kind==K::Structure?4:6;
            if(o.kind==K::Structure||o.kind==K::Vehicle){const double r=o.yaw*3.14159265358979/180;const double m=std::max(3.f,o.radius)*1.3;s->lines.push_back({{p,{p[0]+m*std::sin(r),p[1]+m*std::cos(r),p[2]}},c,w,false});}   // which way it faces
            if(tall>0){mod::overlay::Line pole;pole.color=c;pole.width=w;pole.points={p,{p[0],p[1],p[2]+tall}};s->lines.push_back(pole);}
            std::string name=o.kind==K::Start?"Start":o.kind==K::Finish?"Delivery point":o.kind==K::Vehicle?(o.name.empty()?std::string(mod::vehiclekinds::find(o.asset)->title):o.name):o.kind==K::Cargo?(o.name.empty()?std::string(mod::cargokinds::find(o.asset)->title):o.name):o.kind==K::Checkpoint?(o.name.empty()?"Checkpoint":o.name)+(++n?"":""):o.kind==K::Patrol?o.id.substr(o.id.find('.')+1):o.kind==K::Weather?std::string(mod::skykinds::find(o.asset)->title)+" "+std::to_string(int(o.radius))+" m":o.kind==K::Area&&o.asset=="capture"?std::string("Capture zone"):o.kind==K::Area?(mod::scenejob::messageOf(editor->draft(),o.id).empty()?"Area "+std::to_string(int(o.radius))+" m":"\""+mod::scenejob::messageOf(editor->draft(),o.id)+"\""):(o.name.empty()?(o.kind==K::Structure?std::string(mod::buildkinds::find(o.asset)->title):mod::assets::shown(o.asset).title?std::string(mod::assets::shown(o.asset).title):o.asset):o.name)+(o.count>1?" x"+std::to_string(o.count):"");
            s->labels.push_back({{p[0],p[1],p[2]+tall},name,c});
            if(o.kind==K::Start||o.kind==K::Checkpoint)way.points.push_back({p[0],p[1],p[2]+0.5});}
        if(way.points.size()>1)s->lines.push_back(way);
        // What sets off what: from the place to the enemy it brings.
        for(auto& l:mod::scenejob::links(editor->draft())){const mod::scene::Object *a=nullptr,*b=nullptr;for(auto& o:things){if(o.id==l.first)a=&o;if(o.id==l.second)b=&o;}
            if(!a||!b)continue;
            auto p=at(a->at),q=at(b->at);const double d=std::hypot(q[0]-p[0],q[1]-p[1]);if(d<0.5)continue;
            const double ux=(q[0]-p[0])/d,uy=(q[1]-p[1])/d,h=std::min(3.0,d/4);mod::overlay::Line r;r.color=Blue;r.width=3;p[2]+=0.5;q[2]+=0.5;
            r.points={p,q,{q[0]-ux*h-uy*h*0.5,q[1]-uy*h+ux*h*0.5,q[2]},q,{q[0]-ux*h+uy*h*0.5,q[1]-uy*h-ux*h*0.5,q[2]}};s->lines.push_back(r);}
        for(auto& l:editor->draft().paths){mod::overlay::Line r;r.color=Orange;r.closed=l.mode==mod::jobs::PathMode::Loop;for(auto& p:l.decoded)r.points.push_back(at(p));s->lines.push_back(r);}
        mod::flyedit::Seen seen;seen.chosen=chosen.size();for(auto& o:things)if(seen.chosen&&o.id==chosen.front()){seen.area=o.kind==mod::scene::Kind::Area||o.kind==mod::scene::Kind::Finish;seen.count=o.kind==mod::scene::Kind::Enemy?o.count:0;}
        seen.words=editor->writing().most==mod::jobs::MessageMax?"message":seen.chosen?"name":"name the job";
        {const auto& d=editor->draft();std::string rules=d.has(mod::jobs::Mode::Hostile)?"Hostile race":d.has(mod::jobs::Mode::Race)?"Race":"Played together";
         if(const auto* p=mod::jobs::pointsOf(d))rules+="  |  first to "+std::to_string(p->cases)+" points";
         if(d.hour)for(auto& h:mod::skykinds::Hours)if(h.hour==*d.hour)rules+=std::string("  |  ")+h.title;
         s->rules=rules;}
        s->title=editor->draft().name;if(flyWriting){s->asks=flyAsks.what+"   (Enter keeps it, Esc leaves it)";s->typed=flyTyped;}
        if(flyReturn!=FlyReturn::No)s->action=flyReturn==FlyReturn::Play?"Going to the start of the job...":"Back to Sam...";
        else{const auto h=flyHand->hints(flyAim,seen,flyPadUsed);s->action=h.action;s->ready=h.ready;s->before=h.before;s->item=h.item;s->after=h.after;s->keys=h.keys;s->categories=h.categories;s->category=h.category;}
        if(!flySay.empty()&&mod::nowMs()<flySayUntil){s->say=flySay;s->good=flyGood;}
        mod::overlay::publish(std::move(s));
        if(!flyOverlayNoted&&(mod::overlay::drawing()||!mod::overlay::trouble().empty())){flyOverlayNoted=true;
            note(("OVERLAY "+(mod::overlay::trouble().empty()?std::string("drawing"):"not drawing: "+mod::overlay::trouble())+"\n").c_str());}
    }
    std::string Runtime::flyText() const {
        if(!flyEditing||!flyHand||!editor)return {};
        if(flyReturn!=FlyReturn::No)return "Strandbox\n"+std::string(flyReturn==FlyReturn::Play?"Going to the start of the job...":"Back to Sam...");
        mod::flyedit::Seen seen;seen.chosen=editor->selected().size();
        std::string s=editor->draft().name+"\n";
        if(seen.chosen){for(auto& o:editor->things())if(o.id==editor->selected().front()){seen.area=o.kind==mod::scene::Kind::Area||o.kind==mod::scene::Kind::Finish;seen.size=o.radius;seen.count=o.count;
            s+="Chosen: "+(seen.chosen>1?std::to_string(seen.chosen)+" things":(o.asset.empty()?std::string(mod::scene::kindName(o.kind)):o.asset)+" "+o.id+(o.kind==mod::scene::Kind::Enemy?", "+std::to_string(o.count):""))+"\n";break;}}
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
        if(!job&&stageSet.idle())return;
        if(!inWorldNow()&&!flyEditing)return;
#ifndef MOD_FAKE_NETWORK
        const auto anchor=anchorNow();if(!anchor.entity)return;
        if(stagePorter!=anchor.entity){stagePorter=anchor.entity;stageSet.forget();}   // another world
        // What is dragged is away until it is let go: it is not built again at every step, and the view does not meet it.
        {stageWants.clear();const std::vector<std::string> held=editor&&editor->dragging()?editor->selected():std::vector<std::string>();
            if(job)for(auto& o:job->objects)if(const auto* k=mod::buildkinds::find(o.structure);k&&std::find(held.begin(),held.end(),o.id)==held.end()){const auto& p=o.spawn.at;stageWants.push_back({o.id,k->type,{p.x,p.z,p.y},float(o.yaw)});}}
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
    // The weather and the hour of the draft (seen while it is made) or of the run under way, in this game only; the hour it was before
    // comes back afterwards.
    void Runtime::tickJobSky(uint64_t now){
        if(now<jobSkyAt+250||!sampler)return;
        jobSkyAt=now;
        const mod::jobs::Job* job=nullptr;
        if(editor&&editor->active())job=&editor->draft();
        else if(jobGlue&&jobGlue->runner()){using S=mod::jobs::State;const auto st=jobGlue->runner()->state();if(st==S::Held||st==S::Running||st==S::Suspended)job=&jobGlue->runner()->job();}
        const bool sky=job&&(job->hour||mod::jobs::weatherOf(*job));
        if((!sky&&!jobHourWas)||(!inWorldNow()&&!flyEditing))return;
        const auto anchor=anchorNow();if(!anchor.entity)return;
        if(jobSkyPorter!=anchor.entity){jobSkyPorter=anchor.entity;jobHour.reset();jobHourWas.reset();jobSkyRenewed=0;}   // a load: its own hour again
        try{
            if(sky&&mod::jobs::weatherOf(*job)&&!jobWeather)jobWeather=mod::weather::nativeApi(*sampler);
            if(job&&jobWeather){std::string key;for(auto& o:job->objects)if(!o.weather.empty())key+=o.weather+std::to_string(int(o.spawn.at.x))+","+std::to_string(int(o.spawn.at.z))+","+std::to_string(o.spawn.spread)+";";
                if(!key.empty()&&(key!=jobSkyKey||now>=jobSkyRenewed+mod::skykinds::RenewMs)){
                    if(key!=jobSkyKey)note(("JOBSKY "+key+"\n").c_str());
                    jobSkyKey=key;jobSkyRenewed=now;unsigned slot=mod::skykinds::FirstSlot;
                    for(auto& o:job->objects)if(const auto* k=mod::skykinds::find(o.weather))
                        jobWeather->influence(k->rain?mod::weather::Mode::Rain:mod::weather::Mode::Clear,{o.spawn.at.x,o.spawn.at.z,o.spawn.at.y},float(o.spawn.spread),mod::skykinds::LifetimeS,slot++);}}
            const std::optional<unsigned> want=job?job->hour:std::nullopt;
            if(want!=jobHour){
                if(!jobSetTime)jobSetTime=mod::environment::nativeSetTime(*sampler);
                const auto o=mod::environment::Reader(*sampler).read(anchor.pose.position);if(!o.available)return;
                if(want){if(!jobHourWas)jobHourWas=o.hour;jobSetTime(float(*want),2);note(("JOBSKY hour "+std::to_string(*want)+" (it was "+std::to_string(o.hour)+")\n").c_str());}
                else if(jobHourWas){jobSetTime(*jobHourWas,2);note(("JOBSKY hour back to "+std::to_string(*jobHourWas)+"\n").c_str());jobHourWas.reset();}
                jobHour=want;}
        }catch(const std::exception& e){if(!jobSkyNoted){jobSkyNoted=true;note((std::string("JOBSKY unavailable: ")+e.what()+"\n").c_str());}}
    }
    // The loaded run's own cargo: made at its places once the run is under way (the convoy's host makes it, the others see it as
    // any case set down), followed, and taken away when the run is over. What Runner is told: jobCargo.
    void Runtime::tickJobCargo(uint64_t now){
        if(now<jobCargoAt+500||!sampler)return;
        jobCargoAt=now;
        const mod::jobs::Job* job=nullptr;bool host=true,alone=true;
        if(jobGlue&&jobGlue->runner()){using S=mod::jobs::State;const auto& r=*jobGlue->runner();const auto st=r.state();
            if((st==S::Held||st==S::Running||st==S::Suspended)&&mod::jobs::ownCargo(r.job()))job=&r.job();
            if(jobGlue->serial()!=jobCargoRun){if(jobCargoSet.idle())jobCargoRun=jobGlue->serial();else job=nullptr;}   // the last run's goes first
            host=jobGlue->mayHost();alone=r.team()==0;}
        if(!job)jobCargo.reset();
        if((!job&&jobCargoSet.idle())||!inWorldNow())return;
        const auto anchor=anchorNow();uint64_t manager=0;
        if(!anchor.entity||!cargoManagerSlot||!sampler->read(cargoManagerSlot,&manager,8)||!manager)return;
        if(!cargoCreate||!cargoDelete){if(!jobCargoNoted){jobCargoNoted=true;note("JOBCARGO cargo cannot be made in this game build\n");}return;}
        const auto& table=cargoSnap.take(*sampler,manager,cargoManagerVtable,now,mod::activeTimers().cargoFullScanMs);
        const auto carried=mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager);
        if(table.empty()||!carried)return;
        std::vector<mod::cargoset::Want> wants;
        if(job)for(auto& o:job->objects)if(const auto* k=mod::cargokinds::find(o.cargo)){const auto& p=o.spawn.at;wants.push_back({o.id,k->hash,{p.x,p.z,p.y}});}
        std::vector<mod::jobs::Sample::Piece> pieces;auto point=[](const std::array<double,3>& p){return mod::jobs::Point{p[0],p[2],p[1]};};
        if(!host){   // the host's pieces have records of their own here: told by their kind
            std::map<uint32_t,unsigned> have;for(auto& c:*carried)++have[c.hash];
            for(auto& w:wants){auto& n=have[w.hash];const bool with=n>0;if(with)--n;pieces.push_back({point(with?anchor.pose.position:w.at),with,with});}
            jobCargo=pieces;return;}
        std::set<uint32_t> with;for(auto& c:*carried)with.insert(c.index);
        std::vector<mod::cargoset::Seen> seen;for(auto& r:table)seen.push_back({r.index,r.hash,mod::cargo::location(r)==mod::cargo::InWorld,with.count(r.index)>0,r.position});
        const auto step=jobCargoSet.step(wants,job!=nullptr,seen,anchor.pose.position,now);
        for(auto i:step.remove){cargoDelete(i);note(("JOBCARGO record "+std::to_string(i)+" taken away\n").c_str());}
        for(auto& w:step.make){mod::puppet::Transform t;t.position=w.at;t.position[2]+=0.3;t.rotation={1,0,0,0,1,0,0,0,1};cargoCreate(w.hash,t);
            note(("JOBCARGO "+w.id+" asked for\n").c_str());}
        for(auto& f:step.found){char b[160];std::snprintf(b,sizeof b,"JOBCARGO %s lies at %.2f %.2f %.2f\n",f.id.c_str(),f.at[0],f.at[1],f.at[2]);note(b);}
        for(auto& id:step.lost)note(("JOBCARGO "+id+" is lost\n").c_str());
        if(!job)return;
        // In a convoy only what someone carries counts: a set-down piece would be counted by everyone who sees it.
        unsigned there=0,mine=0;for(auto& p:step.pieces){there+=p.there;mine+=p.carried;pieces.push_back({point(p.at),p.there&&(alone||p.carried),p.carried});}
        const std::string line="JOBCARGO "+std::to_string(there)+" of "+std::to_string(wants.size())+" there, "+std::to_string(mine)+" carried\n";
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
        if((!job&&jobVehicles.empty())||!inWorldNow())return;
        const auto anchor=anchorNow();if(!anchor.entity)return;
        if(!debugVehicles){if(jobVehicleNoted)return;
#ifdef MOD_FAKE_NETWORK
            debugVehicles=fakeParkedApi();
#else
            try{debugVehicles=mod::parked::nativeApi(*sampler);}catch(const std::exception& e){jobVehicleNoted=true;note((std::string("JOBVEHICLE unavailable: ")+e.what()+"\n").c_str());return;}
#endif
        }
        if(jobVehiclePorter!=anchor.entity){jobVehiclePorter=anchor.entity;jobVehicles.clear();}   // another world
        const auto copies=debugVehicles->copies();mod::vehicle::Reader reader(*sampler);const auto riding=reader.read(mod::nowUs());
        for(auto it=jobVehicles.begin();it!=jobVehicles.end();){auto& v=it->second;const auto c=copies.find(v.id);
            if(c!=copies.end()&&c->second.entity&&!v.there){v.there=true;note(("JOBVEHICLE "+it->first+" stands there as "+v.id+"\n").c_str());}
            if(job&&v.run==run){++it;continue;}
            if(c==copies.end()){if(!v.there&&now<v.at+mod::parked::AppearMs){++it;continue;}it=jobVehicles.erase(it);continue;}   // gone, or never came
            if(!riding.available||riding.riding){++it;continue;}   // never from under him
            if(debugVehicles->remove(v.id)){note(("JOBVEHICLE "+it->first+" taken away\n").c_str());it=jobVehicles.erase(it);}else ++it;}
        if(!job)return;
        for(auto& o:job->objects){const auto* k=mod::vehiclekinds::find(o.vehicle);if(!k||jobVehicles.count(o.id))continue;
            const auto& p=o.spawn.at;const auto& me=anchor.pose.position;if(std::hypot(p.x-me[0],p.z-me[1])>300)continue;
            const double a=o.yaw*3.14159265358979/180;const float c=float(std::cos(a)),s=float(std::sin(a));
            mod::parked::Vehicle v;v.id="yjob-"+std::to_string(std::hash<std::string>{}(mod::runStamp())%1000000)+"-"+std::to_string(++jobVehicleSerial);
            v.kind=k->kind;v.area=gameArea;v.at.position={p.x,p.z,p.y+0.5};v.at.rotation={c,-s,0,s,c,0,0,0,1};   // rows right, forward, up; 0 north, 90 east
            std::set<uint64_t> before;if(debugVehicles->unitActors)for(auto& u:debugVehicles->unitActors(v.kind))before.insert(u.actor);
            const bool asked=debugVehicles->spawn(v);note(("JOBVEHICLE "+o.id+" "+o.vehicle+(asked?" asked for as ":" refused as ")+v.id+"\n").c_str());
            jobVehicles[o.id]={v.id,now,run,false};
            if(asked){if(vehicleBodyPorter!=anchor.entity)vehicleBodyRequests.clear();
                vehicleBodyPorter=anchor.entity;vehicleBodyRequests.push_back({mod::vehiclebody::Probe(v,std::move(before),now),false,true});}
            break;}   // one a step
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
