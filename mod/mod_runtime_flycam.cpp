// The editor's free camera, research probe (flycam.h). Lab only: puppet_probe and the command file puppet.flycam.
#include "runtime.h"
#include "runtime_headers.h"
#include <cmath>
#include <iomanip>
#include <sstream>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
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
    void Runtime::tickFlycam(uint64_t now){
        flycamPin(now);
        if(!config.puppetProbe||!sampler||flycamCommand.empty())return;
        const bool flying=flycamCamera&&flycamCamera->held();
        if(!flying&&!commandWaiting(flycamCommand))return;   // (the hold on Sam ran above)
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
        const bool allowed=inWorldNow()&&!(cache.local.flags&(ds::PrivateRoom|ds::Down|ds::Caught|ds::Passenger))&&!spectating();
        if(flying){
            if(!allowed){flycamStop("the game is not in play (menu, event, room, down, caught, riding or watching)");return;}
            switch(flycamCamera->where()){
                case mod::spectate::PushedCamera::Where::Gone:flycamStop("the camera left the stack");return;
                case mod::spectate::PushedCamera::Where::Covered:flycamStop("the game pushed its own camera over it");return;
                default:break;}
            if(flycamEscEdge.pressed(rawKeyDown(0x1b),now)){flycamStop("Esc");return;}
            if(flycamInput.poll){}   // the frame drains the mouse; Esc held back from the game is read above
            if(flycamObserving)flycamApis.observer.set(flycamView.at);
            if(now-flycamLastStatus>=1000){flycamLastStatus=now;flycamStatus("flying");}
        }
        if(!commandWaiting(flycamCommand))return;
        const auto text=takeCommand(flycamCommand);
        const auto c=mod::flycam::parse(text,mod::runStamp());
        using K=mod::flycam::Command::Kind;
        if(c.kind==K::None){note("FLYCAM ignored a malformed or foreign line\n");return;}
        if(c.kind==K::Status){flycamStatus("status");return;}
        if(c.kind==K::Off){if(flycamCamera&&flycamCamera->held())flycamStop("command");else note("FLYCAM off: not flying\n");return;}
        if(c.kind==K::On){
            if(flycamCamera&&flycamCamera->held()){note("FLYCAM on: already flying\n");return;}
            if(!allowed){note("FLYCAM refused: not in play\n");return;}
            if(!flycamApis.stack.available()){note("FLYCAM refused: no camera stack\n");return;}
            auto anchor=anchorNow();
            if(!anchor.entity||!anchor.pose.available){note("FLYCAM refused: no porter\n");return;}
            // Start from the view shown now (the top camera's pose), else 6 m behind and 3 m above Sam.
            std::optional<mod::flycam::View> start;
            if(const uint64_t player=flycamApis.stack.player(anchor.entity))
                if(auto st=flycamApis.stack.stack(player);st&&!st->empty()&&st->back()){
                    const auto p=flycamApis.stack.read(st->back());
                    if(p.available){mod::puppet::Transform t;t.position=p.position;t.rotation=p.rotation;start=mod::flycam::viewOf(t);}}
            if(!start){mod::flycam::View v;v.at=anchor.pose.position;v.at[2]+=3;v.pitch=0.3;start=v;}
            flycamView=*start;flycamSamAt=anchor.pose.position;flycamFrames=0;
            flycamSamT.position=anchor.pose.position;flycamSamT.rotation=anchor.pose.rotation;flycamPins=0;
            const auto t=mod::flycam::transform(flycamView);
            if(!t){note("FLYCAM refused: the start view is not finite\n");return;}
            flycamCamera=std::make_unique<mod::spectate::PushedCamera>(flycamApis.stack,[this](const std::string& row){note(("FLYCAM "+row).c_str());});
            std::string why;
            if(!flycamCamera->push(anchor.entity,*t,why)){note(("FLYCAM refused: "+why+"\n").c_str());flycamCamera.reset();return;}
            if(flycamInput.take&&flycamInput.take())flycamInputHeld=true;
            flycamLastFrame=mod::nowMs();flycamStatus("started");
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
        flycamView=mod::flycam::step(flycamView,in,dt);
        if(const auto t=mod::flycam::transform(flycamView))if(flycamCamera->write(*t))++flycamFrames;
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
