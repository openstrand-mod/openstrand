#include "spectate.h"
#include "fake_memory.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>
using namespace mod::spectate;
using mod::puppet::Transform;

#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"spectate oracle failed line %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)

namespace {
double dist(const std::array<double,3>& a,const std::array<double,3>& b){
    return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));
}
Transform poseAt(double x,double y,double z,double yaw=0){
    const float c=float(std::cos(yaw)),s=float(std::sin(yaw));
    return {{x,y,z},{c,-s,0,s,c,0,0,0,1}};
}
struct FakeEnv {
    uint64_t porter=0x6000,camera=0xa000;
    bool cameraAlive=true,takeOk=true,inputHeld=false,hudUp=false;
    int takeCalls=0,giveCalls=0,writeCalls=0,failNextWrites=0;
    Transform camPose=poseAt(10,20,31.6,0);
    std::optional<Transform> stomp;   // the game's camera component writing its own pose over every mod write
    std::map<uint64_t,Transform> bodies;
    InputSample nextInput{};
    std::vector<std::string> logs;

    CameraApi camApi(){
        CameraApi a;
        a.find=[this](uint64_t p){return p==porter&&cameraAlive?camera:0;};
        a.alive=[this](uint64_t p,uint64_t c){return p==porter&&c==camera&&cameraAlive;};
        a.read=[this](uint64_t c){
            mod::Pose p;
            if(c==camera&&cameraAlive){p.available=p.coherent=true;p.position=camPose.position;p.rotation=camPose.rotation;}
            return p;
        };
        a.write=[this](uint64_t,uint64_t,const Transform& t){
            if(failNextWrites>0){--failNextWrites;return false;}
            camPose=stomp?*stomp:t;++writeCalls;return true;
        };
        a.bodyPose=[this](uint64_t b){
            mod::Pose p;
            auto it=bodies.find(b);
            if(it!=bodies.end()){p.available=p.coherent=true;p.position=it->second.position;p.rotation=it->second.rotation;}
            return p;
        };
        return a;
    }
    InputGate inputGate(){
        InputGate g;
        g.take=[this]{++takeCalls;if(!takeOk)return false;inputHeld=true;return true;};
        g.give=[this]{++giveCalls;inputHeld=false;};
        g.poll=[this]{auto s=nextInput;nextInput={};return s;};
        return g;
    }
    HudCaption hud(){
        HudCaption h;
        h.show=[this](const std::u16string&,const std::u16string&){hudUp=true;return true;};
        h.hide=[this]{hudUp=false;};
        return h;
    }
};
}

int main(){
    // 1. Camera discovery & verification over fake process memory.
    {
        fakemem::Fake g;
        const uint64_t B=g.base,porter=B+0x6000,otherChild=B+0x6800,cam=B+0xa000,cam2=B+0xa400;
        const uint64_t camVt=B+0xff00,otherVt=B+0xff08;
        // porter -> otherChild -> cam
        g.put<uint64_t>(0x6078,otherChild);
        g.put<uint64_t>(0x6800,otherVt);g.put<uint64_t>(0x6870,porter);g.put<uint64_t>(0x6880,cam);
        g.put<uint64_t>(0xa000,camVt);g.put<uint64_t>(0xa070,porter);g.put<uint64_t>(0xa080,0);
        auto s=g.sampler();
        CHECK(findCamera(s,porter,camVt)==cam);
        CHECK(verifyCamera(s,porter,cam,camVt));
        // Wrong parent back-link -> refused (kills MUTANT_SPECTATE_CAMERA_PARENT).
        g.put<uint64_t>(0xa070,B+0x1234);
        CHECK(findCamera(s,porter,camVt)==0);
        CHECK(!verifyCamera(s,porter,cam,camVt));
        g.put<uint64_t>(0xa070,porter);
        // Ambiguous second CameraEntity -> refused (kills MUTANT_SPECTATE_CAMERA_UNIQUE).
        g.put<uint64_t>(0xa080,cam2);
        g.put<uint64_t>(0xa400,camVt);g.put<uint64_t>(0xa470,porter);g.put<uint64_t>(0xa480,0);
        CHECK(findCamera(s,porter,camVt)==0);
        g.put<uint64_t>(0xa080,0);
        // Wrong vtable -> verifyCamera refuses (kills MUTANT_SPECTATE_CAMERA_IDENTITY).
        g.put<uint64_t>(0xa000,otherVt);
        CHECK(!verifyCamera(s,porter,cam,camVt));
    }

    // 2. Free-follow camera geometry: offset, facing, orthonormality, pitch clamp, finite guard.
    {
        const std::array<double,3> target{100.0,200.0,30.0};
        auto t=followCamera(target,0.0,0.0,DefaultPitch,FollowDistance,LookHeight);
        CHECK(t.has_value());
        const std::array<double,3> focus{100.0,200.0,30.0+LookHeight};
        // Distance from focus must equal FollowDistance (kills MUTANT_SPECTATE_OFFSET).
        CHECK(std::abs(dist(t->position,focus)-FollowDistance)<1e-6);
        // At yaw=0 (facing +Y), camera sits behind (-Y) and above (+Z) focus.
        CHECK(t->position[1]<focus[1]-3.0&&t->position[2]>focus[2]+0.5);
        // Forward row points directly from camera to focus.
        const std::array<double,3> dir{(focus[0]-t->position[0])/FollowDistance,(focus[1]-t->position[1])/FollowDistance,(focus[2]-t->position[2])/FollowDistance};
        CHECK(std::abs(t->rotation[3]-dir[0])<1e-4&&std::abs(t->rotation[4]-dir[1])<1e-4&&std::abs(t->rotation[5]-dir[2])<1e-4);
        // Orthonormal right-handed basis (R x F = U).
        const float* r=t->rotation.data();
        const double ux=r[1]*r[5]-r[2]*r[4],uy=r[2]*r[3]-r[0]*r[5],uz=r[0]*r[4]-r[1]*r[3];
        CHECK(std::abs(ux-r[6])<1e-4&&std::abs(uy-r[7])<1e-4&&std::abs(uz-r[8])<1e-4);
        // Extreme pitch is clamped so camera never flips upside down (kills MUTANT_SPECTATE_PITCH).
        auto hi=followCamera(target,0.0,0.0,3.0,FollowDistance,LookHeight);
        auto lo=followCamera(target,0.0,0.0,-3.0,FollowDistance,LookHeight);
        CHECK(hi&&lo&&hi->rotation[8]>0.3f&&lo->rotation[8]>0.8f);
        CHECK(std::abs(hi->rotation[5]-float(-std::sin(MaxPitch)))<1e-4);
        CHECK(std::abs(lo->rotation[5]-float(-std::sin(MinPitch)))<1e-4);
        // Non-finite / absurd coordinates rejected (kills MUTANT_SPECTATE_FINITE).
        CHECK(!followCamera({std::nan(""),0,0},0));
        CHECK(!followCamera({0,std::numeric_limits<double>::infinity(),0},0));
        CHECK(!followCamera({2e7,0,0},0));
        CHECK(!followCamera(target,std::nan("")));
    }

    // 3. Command parser: stamp, valid/invalid relay IDs, stop, orbit.
    {
        auto c=parseCommand("spectate 42 s1","s1");
        CHECK(c.kind==Command::Kind::Watch&&c.id==42);
        auto big=parseCommand("spectate 999999999999999 s1","s1");
        CHECK(big.kind==Command::Kind::Watch&&big.id==999999999999999ull);
        // Wrong stamp rejected (kills MUTANT_SPECTATE_STAMP).
        CHECK(parseCommand("spectate 42 wrong","s1").kind==Command::Kind::None);
        CHECK(parseCommand("stop wrong","s1").kind==Command::Kind::None);
        // Stop forms.
        CHECK(parseCommand("spectate stop s1","s1").kind==Command::Kind::Stop);
        CHECK(parseCommand("spectate 0 s1","s1").kind==Command::Kind::Stop);
        CHECK(parseCommand("stop s1","s1").kind==Command::Kind::Stop);
        CHECK(parseCommand("esc s1","s1").kind==Command::Kind::Stop);
        // Malformed IDs rejected (kills MUTANT_SPECTATE_PARSE).
        CHECK(parseCommand("spectate 007 s1","s1").kind==Command::Kind::None);
        CHECK(parseCommand("spectate -5 s1","s1").kind==Command::Kind::None);
        CHECK(parseCommand("spectate 1000000000000000 s1","s1").kind==Command::Kind::None);
        CHECK(parseCommand("spectate 12abc s1","s1").kind==Command::Kind::None);
        // Orbit.
        auto o=parseCommand("orbit 120 -30 s1","s1");
        CHECK(o.kind==Command::Kind::Orbit&&o.dx==120&&o.dy==-30);
        CHECK(parseCommand("orbit 5000 0 s1","s1").kind==Command::Kind::None);
    }

    // 4. Controller lifecycle: self refusal, visibility/body checks, follow, orbit, Esc restore, input gate.
    {
        FakeEnv env;
        const Transform initialCam=env.camPose;
        Controller ctl(env.camApi(),env.inputGate(),env.hud(),1,[&](const std::string& l){env.logs.push_back(l);});
        LocalContext local{true,env.porter,true,false};
        Target bob{2,0xd000,true,true,"Bob",poseAt(50,60,30,0),0};
        env.bodies[bob.body]=bob.pose;

        // Self refused (kills MUTANT_SPECTATE_SELF).
        CHECK(!ctl.watch(1,"Ann")&&!ctl.active());
        CHECK(!ctl.watch(0,"")&&!ctl.active());

        // Invisible target refused (kills MUTANT_SPECTATE_TARGET_VISIBLE).
        Target hiddenBob=bob;hiddenBob.visible=false;
        CHECK(ctl.watch(2,"Bob"));
        ctl.tick(local,{hiddenBob});
        CHECK(!ctl.active()&&!env.inputHeld&&env.writeCalls==0);

        // Missing body refused (kills MUTANT_SPECTATE_NO_BODY).
        Target noBodyBob=bob;noBodyBob.body=0;noBodyBob.bodyAlive=false;
        CHECK(ctl.watch(2,"Bob"));
        ctl.tick(local,{noBodyBob});
        CHECK(!ctl.active()&&!env.inputHeld&&env.writeCalls==0);

        // Local gameplay disallowed refused (kills MUTANT_SPECTATE_LOCAL_GATE).
        LocalContext blocked=local;blocked.allowed=false;
        CHECK(ctl.watch(2,"Bob"));
        ctl.tick(blocked,{bob});
        CHECK(!ctl.active()&&!env.inputHeld&&env.writeCalls==0);

        // Input take failure refuses start (kills MUTANT_SPECTATE_INPUT).
        env.takeOk=false;
        CHECK(ctl.watch(2,"Bob"));
        ctl.tick(local,{bob});
        CHECK(!ctl.active()&&!env.inputHeld&&env.writeCalls==0);
        env.takeOk=true;

        // Clean start on Bob: input held, HUD shown, camera moved behind Bob.
        CHECK(ctl.watch(2,"Bob"));
        ctl.tick(local,{bob});
        CHECK(ctl.active()&&ctl.target()==2&&ctl.targetBody()==bob.body&&env.inputHeld&&env.hudUp);
        const std::array<double,3> focus{50,60,30+LookHeight};
        CHECK(std::abs(dist(env.camPose.position,focus)-FollowDistance)<1e-5);

        // Per-frame update tracks body movement and checks camera identity (kills MUTANT_SPECTATE_FRAME).
        env.bodies[bob.body]=poseAt(55,62,31,0);
        CHECK(ctl.frame());
        const std::array<double,3> focus2{55,62,31+LookHeight};
        CHECK(std::abs(dist(env.camPose.position,focus2)-FollowDistance)<1e-5);
        env.cameraAlive=false;
        CHECK(!ctl.frame());
        env.cameraAlive=true;

        // Mouse orbit rotates around Bob.
        const auto beforeOrbit=env.camPose.position;
        env.nextInput={false,200,40};
        bob.pose=poseAt(55,62,31,0);
        ctl.tick(local,{bob});
        CHECK(dist(env.camPose.position,beforeOrbit)>0.5);
        CHECK(std::abs(dist(env.camPose.position,focus2)-FollowDistance)<1e-5);

        // Esc returns camera to initial saved pose and releases input (kills MUTANT_SPECTATE_ESC, RESTORE, INPUT).
        env.nextInput={true,0,0};
        ctl.tick(local,{bob});
        CHECK(!ctl.active()&&!env.inputHeld&&!env.hudUp);
        CHECK(dist(env.camPose.position,initialCam.position)<1e-9);
        CHECK(ctl.lastReason()=="esc");
    }

    // 5. Never leave camera on a removed, changed, or hidden body; switching preserves original saved camera.
    {
        FakeEnv env;
        const Transform initialCam=env.camPose;
        Controller ctl(env.camApi(),env.inputGate(),env.hud(),1,[&](const std::string& l){env.logs.push_back(l);});
        LocalContext local{true,env.porter,true,false};
        Target bob{2,0xd000,true,true,"Bob",poseAt(40,40,10,0),0};
        Target cee{3,0xd400,true,true,"Cee",poseAt(80,90,12,0),0};
        env.bodies[bob.body]=bob.pose;env.bodies[cee.body]=cee.pose;

        // Start on Bob, then switch to Cee, then Esc -> MUST restore ORIGINAL camera, not Bob's spectate pose!
        // (kills MUTANT_SPECTATE_SWITCH_SAVE)
        CHECK(ctl.watch(2,"Bob"));ctl.tick(local,{bob,cee});
        CHECK(ctl.active()&&ctl.target()==2);
        CHECK(ctl.watch(3,"Cee"));ctl.tick(local,{bob,cee});
        CHECK(ctl.active()&&ctl.target()==3&&ctl.targetBody()==cee.body);
        ctl.stop("esc");
        CHECK(!ctl.active()&&dist(env.camPose.position,initialCam.position)<1e-9);

        // Failed write during target switch must STILL restore the original resting camera.
        CHECK(ctl.watch(2,"Bob"));ctl.tick(local,{bob,cee});
        CHECK(ctl.active()&&ctl.target()==2);
        env.failNextWrites=1;
        CHECK(ctl.watch(3,"Cee"));ctl.tick(local,{bob,cee});
        CHECK(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // Pre-removal hook releases BEFORE body is removed (kills MUTANT_SPECTATE_BODY_GONE).
        CHECK(ctl.watch(2,"Bob"));ctl.tick(local,{bob,cee});
        CHECK(ctl.active());
        ctl.beforeRemove({3});
        CHECK(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // Body entity disappears mid-tick -> immediate stop & restore (kills MUTANT_SPECTATE_BODY_GONE).
        CHECK(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        CHECK(ctl.active());
        ctl.tick(local,{});
        CHECK(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // Body entity pointer changes -> immediate stop & restore (kills MUTANT_SPECTATE_BODY_CHANGED).
        CHECK(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        CHECK(ctl.active());
        Target bobReplaced=bob;bobReplaced.body=0xd800;
        ctl.tick(local,{bobReplaced});
        CHECK(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // Target becomes invisible (private room / cutscene) -> immediate stop & restore (kills MUTANT_SPECTATE_TARGET_VISIBLE).
        CHECK(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        CHECK(ctl.active());
        Target bobAway=bob;bobAway.visible=false;
        ctl.tick(local,{bobAway});
        CHECK(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // Local game event starts while watching -> immediate stop & restore (kills MUTANT_SPECTATE_LOCAL_GATE).
        CHECK(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        CHECK(ctl.active());
        LocalContext ev=local;ev.allowed=false;
        ctl.tick(ev,{bob});
        CHECK(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // World reload (porter entity changes) -> releases input WITHOUT writing to freed old camera (kills MUTANT_SPECTATE_WORLD).
        CHECK(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        CHECK(ctl.active());
        const int writesBefore=env.writeCalls;
        LocalContext reloaded=local;reloaded.porter=0x7000;
        ctl.tick(reloaded,{bob});
        CHECK(!ctl.active()&&!env.inputHeld&&env.writeCalls==writesBefore);
    }

    // 6. The game keeps driving its camera over the mod's writes: stop after OverrideTicks ticks, give input back and
    //    report it (kills MUTANT_SPECTATE_OVERRIDE); a camera that holds the writes keeps spectating.
    {
        FakeEnv env;
        Controller ctl(env.camApi(),env.inputGate(),env.hud(),1,[&](const std::string& l){env.logs.push_back(l);});
        LocalContext local{true,env.porter,true,false};
        Target bob{2,0xd000,true,true,"Bob",poseAt(40,40,10,0),0};
        env.bodies[bob.body]=bob.pose;
        CHECK(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        for(unsigned i=0;i<3*OverrideTicks;++i){ctl.frame();ctl.tick(local,{bob});}
        CHECK(ctl.active()&&!ctl.cameraOverridden());
        env.stomp=poseAt(10,20,31.6,0);
        for(unsigned i=0;i+1<OverrideTicks;++i){ctl.frame();ctl.tick(local,{bob});}
        CHECK(ctl.active());
        ctl.frame();ctl.tick(local,{bob});
        CHECK(!ctl.active()&&!env.inputHeld&&ctl.cameraOverridden()&&ctl.lastReason()=="camera driven by the game");
        // A fresh watch clears the report.
        env.stomp.reset();
        CHECK(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        CHECK(ctl.active()&&!ctl.cameraOverridden());
        ctl.stop("esc");
    }

    std::printf("spectate tests passed\n");
    return 0;
}
