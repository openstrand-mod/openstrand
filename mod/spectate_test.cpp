#include "spectate.h"
#include "fake_memory.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "../common/test_support.h"
using namespace mod::spectate;
using mod::puppet::Transform;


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
        REQUIRE_EXIT(findCamera(s,porter,camVt)==cam);
        REQUIRE_EXIT(verifyCamera(s,porter,cam,camVt));
        // Wrong parent back-link -> refused (kills MUTANT_SPECTATE_CAMERA_PARENT).
        g.put<uint64_t>(0xa070,B+0x1234);
        REQUIRE_EXIT(findCamera(s,porter,camVt)==0);
        REQUIRE_EXIT(!verifyCamera(s,porter,cam,camVt));
        g.put<uint64_t>(0xa070,porter);
        // Ambiguous second CameraEntity -> refused (kills MUTANT_SPECTATE_CAMERA_UNIQUE).
        g.put<uint64_t>(0xa080,cam2);
        g.put<uint64_t>(0xa400,camVt);g.put<uint64_t>(0xa470,porter);g.put<uint64_t>(0xa480,0);
        REQUIRE_EXIT(findCamera(s,porter,camVt)==0);
        g.put<uint64_t>(0xa080,0);
        // Wrong vtable -> verifyCamera refuses (kills MUTANT_SPECTATE_CAMERA_IDENTITY).
        g.put<uint64_t>(0xa000,otherVt);
        REQUIRE_EXIT(!verifyCamera(s,porter,cam,camVt));
    }

    // 2. Free-follow camera geometry: offset, facing, orthonormality, pitch clamp, finite guard.
    {
        const std::array<double,3> target{100.0,200.0,30.0};
        auto t=followCamera(target,0.0,0.0,DefaultPitch,FollowDistance,LookHeight);
        REQUIRE_EXIT(t.has_value());
        const std::array<double,3> focus{100.0,200.0,30.0+LookHeight};
        // Distance from focus must equal FollowDistance (kills MUTANT_SPECTATE_OFFSET).
        REQUIRE_EXIT(std::abs(dist(t->position,focus)-FollowDistance)<1e-6);
        // At yaw=0 (facing +Y), camera sits behind (-Y) and above (+Z) focus.
        REQUIRE_EXIT(t->position[1]<focus[1]-3.0&&t->position[2]>focus[2]+0.5);
        // Forward row points directly from camera to focus.
        const std::array<double,3> dir{(focus[0]-t->position[0])/FollowDistance,(focus[1]-t->position[1])/FollowDistance,(focus[2]-t->position[2])/FollowDistance};
        REQUIRE_EXIT(std::abs(t->rotation[3]-dir[0])<1e-4&&std::abs(t->rotation[4]-dir[1])<1e-4&&std::abs(t->rotation[5]-dir[2])<1e-4);
        // Orthonormal right-handed basis (R x F = U).
        const float* r=t->rotation.data();
        const double ux=r[1]*r[5]-r[2]*r[4],uy=r[2]*r[3]-r[0]*r[5],uz=r[0]*r[4]-r[1]*r[3];
        REQUIRE_EXIT(std::abs(ux-r[6])<1e-4&&std::abs(uy-r[7])<1e-4&&std::abs(uz-r[8])<1e-4);
        // Extreme pitch is clamped so camera never flips upside down (kills MUTANT_SPECTATE_PITCH).
        auto hi=followCamera(target,0.0,0.0,3.0,FollowDistance,LookHeight);
        auto lo=followCamera(target,0.0,0.0,-3.0,FollowDistance,LookHeight);
        REQUIRE_EXIT(hi&&lo&&hi->rotation[8]>0.3f&&lo->rotation[8]>0.8f);
        REQUIRE_EXIT(std::abs(hi->rotation[5]-float(-std::sin(MaxPitch)))<1e-4);
        REQUIRE_EXIT(std::abs(lo->rotation[5]-float(-std::sin(MinPitch)))<1e-4);
        // Non-finite / absurd coordinates rejected (kills MUTANT_SPECTATE_FINITE).
        REQUIRE_EXIT(!followCamera({std::nan(""),0,0},0));
        REQUIRE_EXIT(!followCamera({0,std::numeric_limits<double>::infinity(),0},0));
        REQUIRE_EXIT(!followCamera({2e7,0,0},0));
        REQUIRE_EXIT(!followCamera(target,std::nan("")));
    }

    // 3. Command parser: stamp, valid/invalid relay IDs, stop, orbit.
    {
        auto c=parseCommand("spectate 42 s1","s1");
        REQUIRE_EXIT(c.kind==Command::Kind::Watch&&c.id==42);
        auto big=parseCommand("spectate 999999999999999 s1","s1");
        REQUIRE_EXIT(big.kind==Command::Kind::Watch&&big.id==999999999999999ull);
        // Wrong stamp rejected (kills MUTANT_SPECTATE_STAMP).
        REQUIRE_EXIT(parseCommand("spectate 42 wrong","s1").kind==Command::Kind::None);
        REQUIRE_EXIT(parseCommand("stop wrong","s1").kind==Command::Kind::None);
        // Stop forms.
        REQUIRE_EXIT(parseCommand("spectate stop s1","s1").kind==Command::Kind::Stop);
        REQUIRE_EXIT(parseCommand("spectate 0 s1","s1").kind==Command::Kind::Stop);
        REQUIRE_EXIT(parseCommand("stop s1","s1").kind==Command::Kind::Stop);
        REQUIRE_EXIT(parseCommand("esc s1","s1").kind==Command::Kind::Stop);
        // Malformed IDs rejected (kills MUTANT_SPECTATE_PARSE).
        REQUIRE_EXIT(parseCommand("spectate 007 s1","s1").kind==Command::Kind::None);
        REQUIRE_EXIT(parseCommand("spectate -5 s1","s1").kind==Command::Kind::None);
        REQUIRE_EXIT(parseCommand("spectate 1000000000000000 s1","s1").kind==Command::Kind::None);
        REQUIRE_EXIT(parseCommand("spectate 12abc s1","s1").kind==Command::Kind::None);
        // Orbit.
        auto o=parseCommand("orbit 120 -30 s1","s1");
        REQUIRE_EXIT(o.kind==Command::Kind::Orbit&&o.dx==120&&o.dy==-30);
        REQUIRE_EXIT(parseCommand("orbit 5000 0 s1","s1").kind==Command::Kind::None);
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
        REQUIRE_EXIT(!ctl.watch(1,"Ann")&&!ctl.active());
        REQUIRE_EXIT(!ctl.watch(0,"")&&!ctl.active());

        // Invisible target refused (kills MUTANT_SPECTATE_TARGET_VISIBLE).
        Target hiddenBob=bob;hiddenBob.visible=false;
        REQUIRE_EXIT(ctl.watch(2,"Bob"));
        ctl.tick(local,{hiddenBob});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&env.writeCalls==0);

        // Missing body refused (kills MUTANT_SPECTATE_NO_BODY).
        Target noBodyBob=bob;noBodyBob.body=0;noBodyBob.bodyAlive=false;
        REQUIRE_EXIT(ctl.watch(2,"Bob"));
        ctl.tick(local,{noBodyBob});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&env.writeCalls==0);

        // Local gameplay disallowed refused (kills MUTANT_SPECTATE_LOCAL_GATE).
        LocalContext blocked=local;blocked.allowed=false;
        REQUIRE_EXIT(ctl.watch(2,"Bob"));
        ctl.tick(blocked,{bob});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&env.writeCalls==0);

        // Input take failure refuses start (kills MUTANT_SPECTATE_INPUT).
        env.takeOk=false;
        REQUIRE_EXIT(ctl.watch(2,"Bob"));
        ctl.tick(local,{bob});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&env.writeCalls==0);
        env.takeOk=true;

        // Clean start on Bob: input held, HUD shown, camera moved behind Bob.
        REQUIRE_EXIT(ctl.watch(2,"Bob"));
        ctl.tick(local,{bob});
        REQUIRE_EXIT(ctl.active()&&ctl.target()==2&&ctl.targetBody()==bob.body&&env.inputHeld&&env.hudUp);
        const std::array<double,3> focus{50,60,30+LookHeight};
        REQUIRE_EXIT(std::abs(dist(env.camPose.position,focus)-FollowDistance)<1e-5);

        // Per-frame update tracks body movement and checks camera identity (kills MUTANT_SPECTATE_FRAME).
        env.bodies[bob.body]=poseAt(55,62,31,0);
        REQUIRE_EXIT(ctl.frame());
        const std::array<double,3> focus2{55,62,31+LookHeight};
        REQUIRE_EXIT(std::abs(dist(env.camPose.position,focus2)-FollowDistance)<1e-5);
        env.cameraAlive=false;
        REQUIRE_EXIT(!ctl.frame());
        env.cameraAlive=true;

        // Mouse orbit rotates around Bob.
        const auto beforeOrbit=env.camPose.position;
        env.nextInput={false,200,40};
        bob.pose=poseAt(55,62,31,0);
        ctl.tick(local,{bob});
        REQUIRE_EXIT(dist(env.camPose.position,beforeOrbit)>0.5);
        REQUIRE_EXIT(std::abs(dist(env.camPose.position,focus2)-FollowDistance)<1e-5);

        // Esc returns camera to initial saved pose and releases input (kills MUTANT_SPECTATE_ESC, RESTORE, INPUT).
        env.nextInput={true,0,0};
        ctl.tick(local,{bob});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&!env.hudUp);
        REQUIRE_EXIT(dist(env.camPose.position,initialCam.position)<1e-9);
        REQUIRE_EXIT(ctl.lastReason()=="esc");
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
        REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob,cee});
        REQUIRE_EXIT(ctl.active()&&ctl.target()==2);
        REQUIRE_EXIT(ctl.watch(3,"Cee"));ctl.tick(local,{bob,cee});
        REQUIRE_EXIT(ctl.active()&&ctl.target()==3&&ctl.targetBody()==cee.body);
        ctl.stop("esc");
        REQUIRE_EXIT(!ctl.active()&&dist(env.camPose.position,initialCam.position)<1e-9);

        // Failed write during target switch must STILL restore the original resting camera.
        REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob,cee});
        REQUIRE_EXIT(ctl.active()&&ctl.target()==2);
        env.failNextWrites=1;
        REQUIRE_EXIT(ctl.watch(3,"Cee"));ctl.tick(local,{bob,cee});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // Pre-removal hook releases BEFORE body is removed (kills MUTANT_SPECTATE_BODY_GONE).
        REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob,cee});
        REQUIRE_EXIT(ctl.active());
        ctl.beforeRemove({3});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // Body entity disappears mid-tick -> immediate stop & restore (kills MUTANT_SPECTATE_BODY_GONE).
        REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        REQUIRE_EXIT(ctl.active());
        ctl.tick(local,{});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // The same player's body remade (a new live, visible entity): the watch follows the new body instead of ending
        // (kills MUTANT_SPECTATE_BODY_CHANGED).
        REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        REQUIRE_EXIT(ctl.active());
        Target bobReplaced=bob;bobReplaced.body=0xd800;bobReplaced.pose=poseAt(41,41,10,0);env.bodies[0xd800]=bobReplaced.pose;
        ctl.tick(local,{bobReplaced});
        REQUIRE_EXIT(ctl.active()&&ctl.targetBody()==0xd800&&ctl.retargets()==1);
        REQUIRE_EXIT(ctl.frame()&&std::abs(dist(env.camPose.position,{41,41,10+LookHeight})-FollowDistance)<1e-5);
        ctl.stop("esc");
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // Target becomes invisible (private room / cutscene) -> immediate stop & restore (kills MUTANT_SPECTATE_TARGET_VISIBLE).
        REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        REQUIRE_EXIT(ctl.active());
        Target bobAway=bob;bobAway.visible=false;
        ctl.tick(local,{bobAway});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // Local game event starts while watching -> immediate stop & restore (kills MUTANT_SPECTATE_LOCAL_GATE).
        REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        REQUIRE_EXIT(ctl.active());
        LocalContext ev=local;ev.allowed=false;
        ctl.tick(ev,{bob});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&dist(env.camPose.position,initialCam.position)<1e-9);

        // World reload (porter entity changes) -> releases input WITHOUT writing to freed old camera (kills MUTANT_SPECTATE_WORLD).
        REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        REQUIRE_EXIT(ctl.active());
        const int writesBefore=env.writeCalls;
        LocalContext reloaded=local;reloaded.porter=0x7000;
        ctl.tick(reloaded,{bob});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&env.writeCalls==writesBefore);
    }

    // 6. The game keeps driving its camera over the mod's writes: stop after OverrideTicks ticks, give input back and
    //    report it (kills MUTANT_SPECTATE_OVERRIDE); a camera that holds the writes keeps spectating.
    {
        FakeEnv env;
        Controller ctl(env.camApi(),env.inputGate(),env.hud(),1,[&](const std::string& l){env.logs.push_back(l);});
        LocalContext local{true,env.porter,true,false};
        Target bob{2,0xd000,true,true,"Bob",poseAt(40,40,10,0),0};
        env.bodies[bob.body]=bob.pose;
        REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        for(unsigned i=0;i<3*OverrideTicks;++i){ctl.frame();ctl.tick(local,{bob});}
        REQUIRE_EXIT(ctl.active()&&!ctl.cameraOverridden());
        env.stomp=poseAt(10,20,31.6,0);
        for(unsigned i=0;i+1<OverrideTicks;++i){ctl.frame();ctl.tick(local,{bob});}
        REQUIRE_EXIT(ctl.active());
        ctl.frame();ctl.tick(local,{bob});
        REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&ctl.cameraOverridden()&&ctl.lastReason()=="camera driven by the game");
        // A fresh watch clears the report.
        env.stomp.reset();
        REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
        REQUIRE_EXIT(ctl.active()&&!ctl.cameraOverridden());
        ctl.stop("esc");
    }

    // 7. The camera stack read statically (game_offsets.md, "Pushing a camera for the watched player"): the local
    //    player, the stack bottom..top, the game's component lookup and the plain cameras whose resource may be copied.
    {
        fakemem::Fake g;
        // The fake's player manager (localplayer.h reads it through the image slot) lists p0, then p1.
        const uint64_t B=g.base,list=B+0x8200,p0=B+0x8300,p1=B+0x8400,porter=B+0x6000;
        g.put<int32_t>(fakemem::Fake::Manager+0x38,2);g.put<uint64_t>(fakemem::Fake::Manager+0x40,list);
        g.put<uint64_t>(0x8200,p0);g.put<uint64_t>(0x8208,p1);
        g.put<uint32_t>(0x8388,1);g.data[0x8378]=1;g.put<uint64_t>(0x8370,porter);          // p0: player number 1
        g.put<uint32_t>(0x8488,0);g.data[0x8478]=1;g.data[0x8479]=0;g.put<uint64_t>(0x8470,porter);
        auto s=g.sampler();
        REQUIRE_EXIT(findPlayer(s,porter)==p1);
        REQUIRE_EXIT(findPlayer(s,B+0x1234)==0);
        REQUIRE_EXIT(playerLive(s,p1)&&!playerLive(s,p0));
        g.data[0x8479]=1;REQUIRE_EXIT(findPlayer(s,porter)==0&&!playerLive(s,p1));g.data[0x8479]=0;   // not a local human
        // Stack: three weak entries (camera + 0x20), the middle one emptied by the game.
        const uint64_t camA=B+0x9000,camB=B+0x9400,camC=B+0x9800,camVt=B+0xff00,otherVt=B+0xff08,third=B+0xa000;
        g.put<int32_t>(0x84e8,3);g.put<uint64_t>(0x84f0,B+0x8800);
        g.put<uint64_t>(0x8800,camA+0x20);g.put<uint64_t>(0x8818,0);g.put<uint64_t>(0x8830,camC+0x20);
        auto st=readStack(s,p1);
        REQUIRE_EXIT(st&&st->size()==3&&(*st)[0]==camA&&(*st)[1]==0&&(*st)[2]==camC);
        g.put<int32_t>(0x84e8,int32_t(MaxStack)+1);REQUIRE_EXIT(!readStack(s,p1));g.put<int32_t>(0x84e8,3);
        // Component lookup: record id 0x40, range 3 (a subclass id 0x42 counts; kills MUTANT_SPECTATE_COMPONENT_RANGE).
        g.put<uint16_t>(0xa000,0x40);g.put<uint16_t>(0xa002,3);
        auto table=[&](uint64_t cam,std::vector<uint16_t> ids){size_t o=size_t(cam-B);g.put<int32_t>(o+0xa0,int32_t(ids.size()));
            g.put<uint64_t>(o+0xa8,cam+0x200);for(size_t i=0;i<ids.size();++i)g.put<uint16_t>(o+0x200+2*i,ids[i]);};
        g.put<uint64_t>(0x9000,camVt);table(camA,{5,9});            // plain
        g.put<uint64_t>(0x9400,camVt);table(camB,{5,0x42});         // has the third-person component (subclass id)
        g.put<uint64_t>(0x9800,otherVt);table(camC,{5});            // another camera class
        REQUIRE_EXIT(hasComponent(s,camA,third)==std::optional<bool>(false));
        REQUIRE_EXIT(hasComponent(s,camB,third)==std::optional<bool>(true));
        g.put<uint16_t>(0xa000,0xffff);REQUIRE_EXIT(!hasComponent(s,camA,third));g.put<uint16_t>(0xa000,0x40);
        REQUIRE_EXIT(plainCameras(s,{camA,camB,camC},camVt,{third})==std::vector<uint64_t>{camA});
        REQUIRE_EXIT(plainCameras(s,{camB},camVt,{third}).empty());
        // Camera resources (the system assets' one, live): exact class, component resources without a third-person one
        // (kills MUTANT_SPECTATE_RESOURCE_THIRD). gn72: the porter camera's resource lists the DS third-person resource.
        {
            const uint64_t res=B+0xb000,resVt=B+0xff20,tpVt=B+0xff28,dsVt=B+0xff30,sceneVt=B+0xff38,list=B+0xb100;
            const uint64_t scene=B+0xb200,ds=B+0xb300;
            g.put<uint64_t>(0xb000,resVt);g.put<int32_t>(0xb090,1);g.put<uint64_t>(0xb098,list);g.put<uint64_t>(0xb100,scene);
            g.put<uint64_t>(0xb200,sceneVt);g.put<uint64_t>(0xb300,dsVt);
            REQUIRE_EXIT(plainResource(s,res,resVt,{tpVt,dsVt}));
            REQUIRE_EXIT(!plainResource(s,res,B+0xff40,{tpVt,dsVt}));                // another resource class
            g.put<int32_t>(0xb090,2);g.put<uint64_t>(0xb108,ds);             // + the DS third-person resource
            REQUIRE_EXIT(!plainResource(s,res,resVt,{tpVt,dsVt}));
            g.put<uint64_t>(0xb108,0);REQUIRE_EXIT(!plainResource(s,res,resVt,{tpVt,dsVt}));   // unreadable entry
            g.put<int32_t>(0xb090,0);REQUIRE_EXIT(plainResource(s,res,resVt,{tpVt,dsVt}));
            g.put<int32_t>(0xb090,65);REQUIRE_EXIT(!plainResource(s,res,resVt,{tpVt,dsVt}));
            // The flyover resource (live gn105: no component resources) is accepted only with none
            // (kills MUTANT_SPECTATE_FLYOVER_EMPTY).
            g.put<int32_t>(0xb090,0);REQUIRE_EXIT(plainResource(s,res,resVt,{tpVt,dsVt},0));
            g.put<int32_t>(0xb090,1);g.put<uint64_t>(0xb100,scene);
            REQUIRE_EXIT(plainResource(s,res,resVt,{tpVt,dsVt})&&!plainResource(s,res,resVt,{tpVt,dsVt},0));
        }
        // Live gn68: the porter's camera carries the DS subclass (id 6445) while the base record says 6592, both range 0.
        // Both records are checked (kills MUTANT_SPECTATE_THIRD_DS).
        {
            const uint64_t base=B+0xa010,ds=B+0xa020;
            g.put<uint16_t>(0xa010,6592);g.put<uint16_t>(0xa012,0);g.put<uint16_t>(0xa020,6445);g.put<uint16_t>(0xa022,0);
            table(camA,{6445,6487,6664});
            REQUIRE_EXIT(hasComponent(s,camA,base)==std::optional<bool>(false));
            REQUIRE_EXIT(hasAnyComponent(s,camA,{base,ds})==std::optional<bool>(true));
            REQUIRE_EXIT(plainCameras(s,{camA,camC},camVt,{base,ds}).empty());
            table(camA,{5,9});
            REQUIRE_EXIT(hasAnyComponent(s,camA,{base,ds})==std::optional<bool>(false));
            g.put<uint16_t>(0xa020,0xffff);REQUIRE_EXIT(!hasAnyComponent(s,camA,{base,ds}));g.put<uint16_t>(0xa020,6445);
        }
        // Live 2026-11-22: the stack held only the porter's camera (the top, a child of the porter, its type table
        // without the third-person id). Copying it crashed the game. The top is never a template (kills
        // MUTANT_SPECTATE_TEMPLATE_TOP), nor a camera with a parent (kills MUTANT_SPECTATE_TEMPLATE_PARENT).
        REQUIRE_EXIT(plainCameras(s,{camA},camVt,{third}).empty());
        REQUIRE_EXIT(plainCameras(s,{camC,camA},camVt,{third}).empty());
        g.put<uint64_t>(0x9070,porter);
        REQUIRE_EXIT(plainCameras(s,{camA,camC},camVt,{third}).empty());
        g.put<uint64_t>(0x9070,0);
        REQUIRE_EXIT(plainCameras(s,{camA,camC},camVt,{third})==std::vector<uint64_t>{camA});
    }

    // 8. The camera-stack route: one camera pushed for the watch, written behind the body, popped exactly once on every
    //    stop path, and never a camera of the game.
    {
        struct FakeStack {
            uint64_t player=0x9000,porter=0x6000;bool live=true,pushBelow=false,refuseMake=false;
            std::vector<uint64_t> stack{0xb000,0xa000};           // the game's default camera, the porter's camera
            uint64_t next=0xc000;std::vector<uint64_t> made,removed,notOurs;
            std::vector<std::pair<uint64_t,uint64_t>> pops;int pushes=0,writes=0;
            std::map<uint64_t,Transform> poses;std::optional<Transform> stomp;
            static bool has(const std::vector<uint64_t>& v,uint64_t x){return std::find(v.begin(),v.end(),x)!=v.end();}
            StackApi api(){
                StackApi a;
                a.player=[this](uint64_t p){return p==porter?player:0;};
                a.live=[this](uint64_t p){return live&&p==player;};
                a.stack=[this](uint64_t p)->std::optional<std::vector<uint64_t>>{if(p!=player||!live)return std::nullopt;return stack;};
                a.make=[this](uint64_t,const Transform& t)->uint64_t{if(refuseMake)return 0;uint64_t c=next+=0x400;made.push_back(c);poses[c]=t;return c;};
                a.ours=[this](uint64_t c){return has(made,c)&&!has(removed,c)&&!has(notOurs,c);};
                a.push=[this](uint64_t,uint64_t c){++pushes;if(pushBelow)stack.insert(stack.end()-1,c);else stack.push_back(c);};
                a.pop=[this](uint64_t p,uint64_t c){pops.push_back({p,c});auto it=std::find(stack.begin(),stack.end(),c);if(it!=stack.end())stack.erase(it);};
                a.write=[this](uint64_t c,const Transform& t){++writes;poses[c]=stomp?*stomp:t;return true;};
                a.read=[this](uint64_t c){mod::Pose p;auto it=poses.find(c);if(it!=poses.end()){p.available=p.coherent=true;p.position=it->second.position;p.rotation=it->second.rotation;}return p;};
                a.remove=[this](uint64_t c){removed.push_back(c);};
                return a;
            }
        };
        const std::vector<uint64_t> gameStack{0xb000,0xa000};
        Target bob{2,0xd000,true,true,"Bob",poseAt(40,40,10,0),0};
        const std::array<double,3> focus{40,40,10+LookHeight};
        // One watch started on the stack route; `stopper` ends it; the camera the mod pushed must be popped exactly once.
        auto runStop=[&](const char* what,const std::function<void(Controller&,FakeEnv&,FakeStack&,LocalContext&)>& stopper){
            FakeEnv env;FakeStack fs;
            uint64_t cam=0;
            {
                Controller ctl(env.camApi(),env.inputGate(),env.hud(),1,[&](const std::string& l){env.logs.push_back(l);},fs.api());
                LocalContext local{true,env.porter,true,false};
                env.bodies[bob.body]=bob.pose;
                REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
                REQUIRE_EXIT(ctl.active()&&std::string(ctl.route())=="stack"&&ctl.pushed().held());
                cam=ctl.cameraEntity();
                REQUIRE_EXIT(cam&&fs.stack.back()==cam&&fs.stack.size()==3&&ctl.pushed().top()==cam&&ctl.pushed().depth()==3);
                REQUIRE_EXIT(std::abs(dist(fs.poses[cam].position,focus)-FollowDistance)<1e-5);
                REQUIRE_EXIT(env.writeCalls==0);                         // the porter's own camera is never written on this route
                ctl.frame();ctl.tick(local,{bob});
                REQUIRE_EXIT(ctl.active());
                stopper(ctl,env,fs,local);
                if(std::string(what)!="shutdown")REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&!ctl.pushed().held());
            }
            if(fs.pops.size()!=1||fs.pops[0]!=std::make_pair(fs.player,cam)||fs.stack!=gameStack||!FakeStack::has(fs.removed,cam)){
                std::fprintf(stderr,"stop path '%s': pops=%zu stack=%zu\n",what,fs.pops.size(),fs.stack.size());REQUIRE_EXIT(false);}
        };
        // Every stop path pops (kills MUTANT_SPECTATE_POP_RELEASE).
        runStop("esc",[](Controller& c,FakeEnv& e,FakeStack&,LocalContext& l){e.nextInput={true,0,0};c.tick(l,{Target{2,0xd000,true,true,"Bob",poseAt(40,40,10,0),0}});});
        runStop("range",[](Controller& c,FakeEnv&,FakeStack&,LocalContext& l){c.tick(l,{});});
        runStop("body removed",[](Controller& c,FakeEnv&,FakeStack&,LocalContext&){c.beforeRemove({});});
        runStop("private room",[](Controller& c,FakeEnv&,FakeStack&,LocalContext& l){Target t{2,0xd000,false,true,"Bob",poseAt(40,40,10,0),0};c.tick(l,{t});});
        runStop("local gate",[](Controller& c,FakeEnv&,FakeStack&,LocalContext& l){LocalContext ev=l;ev.allowed=false;c.tick(ev,{Target{2,0xd000,true,true,"Bob",poseAt(40,40,10,0),0}});});
        runStop("world change",[](Controller& c,FakeEnv&,FakeStack&,LocalContext& l){LocalContext w=l;w.porter=0x7000;c.tick(w,{Target{2,0xd000,true,true,"Bob",poseAt(40,40,10,0),0}});});
        runStop("command",[](Controller& c,FakeEnv&,FakeStack&,LocalContext&){c.stop("command");});
        runStop("shutdown",[](Controller&,FakeEnv&,FakeStack&,LocalContext&){});   // the destructor stops
        runStop("driven by the game",[](Controller& c,FakeEnv&,FakeStack& f,LocalContext& l){
            f.stomp=poseAt(1,2,3,0);Target t{2,0xd000,true,true,"Bob",poseAt(40,40,10,0),0};
            for(unsigned i=0;i<OverrideTicks;++i){c.frame();c.tick(l,{t});}
            REQUIRE_EXIT(c.cameraOverridden()&&c.lastReason()=="camera driven by the game");});

        // A camera of the game pushed over the mod's (an event of this game): the watch ends, only the mod's camera is
        // popped and the game's stays on top (kills MUTANT_SPECTATE_COVERED and MUTANT_SPECTATE_POP_FOREIGN).
        {
            FakeEnv env;FakeStack fs;env.bodies[bob.body]=bob.pose;
            Controller ctl(env.camApi(),env.inputGate(),env.hud(),1,[&](const std::string& l){env.logs.push_back(l);},fs.api());
            LocalContext local{true,env.porter,true,false};
            REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
            const uint64_t cam=ctl.cameraEntity();
            fs.stack.push_back(0xe000);
            ctl.tick(local,{bob});
            REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&ctl.lastReason()=="game camera took the view");
            REQUIRE_EXIT(fs.pops.size()==1&&fs.pops[0].second==cam);
            REQUIRE_EXIT((fs.stack==std::vector<uint64_t>{0xb000,0xa000,0xe000}));
        }
        // The mod's camera went with the world and the address now holds something else: nothing is popped or removed
        // (kills MUTANT_SPECTATE_POP_GONE).
        {
            FakeEnv env;FakeStack fs;env.bodies[bob.body]=bob.pose;
            Controller ctl(env.camApi(),env.inputGate(),env.hud(),1,[&](const std::string& l){env.logs.push_back(l);},fs.api());
            LocalContext local{true,env.porter,true,false};
            REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
            const uint64_t cam=ctl.cameraEntity();
            fs.notOurs.push_back(cam);                       // same address on the stack, no longer the mod's entity
            ctl.tick(local,{bob});
            REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&ctl.lastReason()=="camera lost");
            REQUIRE_EXIT(fs.pops.empty()&&fs.removed.empty()&&fs.stack.back()==cam&&ctl.pushed().popSkipped()==1);
        }
        // A push that does not leave the camera on top is refused: that camera (the mod's) is popped and removed, and
        // the watch ends (kills MUTANT_SPECTATE_PUSH_TOP).
        {
            FakeEnv env;FakeStack fs;fs.pushBelow=true;env.bodies[bob.body]=bob.pose;
            Controller ctl(env.camApi(),env.inputGate(),env.hud(),1,[&](const std::string& l){env.logs.push_back(l);},fs.api());
            LocalContext local{true,env.porter,true,false};
            REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
            REQUIRE_EXIT(!ctl.active()&&ctl.pushRefusal()=="push did not put the camera on top");
            REQUIRE_EXIT(fs.pops.size()==1&&fs.stack==gameStack&&fs.removed.size()==1&&!ctl.pushed().held()&&env.writeCalls==0);
        }
        // No camera to copy (live gn63/gn68: only the porter's camera in play): refused before any game call, input given
        // back, the porter's camera never written, and cameraOverridden() set so the roster's watch shows the map marker
        // (kills MUTANT_SPECTATE_REFUSAL_MARKER).
        {
            FakeEnv env;FakeStack fs;fs.refuseMake=true;env.bodies[bob.body]=bob.pose;
            Controller ctl(env.camApi(),env.inputGate(),env.hud(),1,[&](const std::string& l){env.logs.push_back(l);},fs.api());
            LocalContext local{true,env.porter,true,false};
            REQUIRE_EXIT(ctl.watch(2,"Bob"));ctl.tick(local,{bob});
            REQUIRE_EXIT(!ctl.active()&&!env.inputHeld&&env.takeCalls==env.giveCalls&&env.writeCalls==0);
            REQUIRE_EXIT(ctl.pushRefusal()=="no plain camera to copy"&&fs.pushes==0&&fs.pops.empty()&&fs.stack==gameStack);
            REQUIRE_EXIT(ctl.cameraOverridden()&&ctl.refusals()==1&&ctl.starts()==0);
            auto notes=ctl.takeNotices();
            REQUIRE_EXIT(!notes.empty()&&notes.back()==u"Spectate unavailable: the game keeps its own camera.");
        }
        // Popped exactly once: a second pop does nothing, and a second watch pushes (and pops) a new camera
        // (kills MUTANT_SPECTATE_POP_TWICE).
        {
            FakeStack fs;std::string why;
            PushedCamera pc(fs.api(),nullptr);
            REQUIRE_EXIT(pc.push(fs.porter,poseAt(1,2,3,0),why)&&pc.held());
            std::string again;REQUIRE_EXIT(!pc.push(fs.porter,poseAt(1,2,3,0),again)&&again=="a camera is already pushed"&&fs.pushes==1);
            REQUIRE_EXIT(pc.pop("esc")&&!pc.held());
            REQUIRE_EXIT(!pc.pop("esc")&&fs.pops.size()==1&&fs.stack==gameStack);
            REQUIRE_EXIT(pc.push(fs.porter,poseAt(1,2,3,0),why));
            REQUIRE_EXIT(pc.pop("esc")&&fs.pops.size()==2&&fs.pops[0].second!=fs.pops[1].second&&fs.stack==gameStack);
        }
    }

    // 9. The pad script's input during and right after a watch (live gn111): held back while spectating; a key still
    //    down when the watch ends stays away from the game until released, other keys pass (kills
    //    MUTANT_SPECTATE_SCRIPT_LATCH).
    {
        ScriptedHold h;
        auto keys=[](std::initializer_list<uint8_t> vks,uint8_t mouse=0){mod::pad::Keys k;for(auto v:vks)k.vk[k.count++]=v;k.mouseButtons=mouse;k.mouseX=40;return k;};
        mod::pad::Gamepad g;g.buttons=1;auto k=keys({0x1b},1);
        h.filter(true,g,k);
        REQUIRE_EXIT(k.count==0&&k.mouseButtons==0&&k.mouseX==0&&g.buttons==0&&h.latched()==1);
        g=mod::pad::Gamepad{};k=keys({0x1b,'W'},1);
        h.filter(false,g,k);                                   // the watch ended, Esc and the left button still down
        REQUIRE_EXIT(k.count==1&&k.vk[0]=='W'&&k.mouseButtons==0);
        k=keys({'W'});h.filter(false,g,k);                     // Esc released
        REQUIRE_EXIT(h.latched()==0&&k.count==1);
        k=keys({0x1b},1);h.filter(false,g,k);                  // pressed again later: the game's
        REQUIRE_EXIT(k.count==1&&k.vk[0]==0x1b&&k.mouseButtons==1);
    }

    std::printf("spectate tests passed\n");
    return 0;
}
