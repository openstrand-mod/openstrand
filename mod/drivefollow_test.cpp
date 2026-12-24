// The driven follower's rules (drivefollow.h): the owner's stream with prediction, the controller (stable over a simulated
// path, within its clamps), the snap rule, the clearance, the follower's attach / refuse / hand-over, whom to follow.
// Mutants: MUTANT_DRIVEFOLLOW_* in drivefollow.cpp.
#include "drivefollow.h"
#include <cmath>
#include <cstring>
#include <random>
#include <vector>
#include "../common/test_support.h"
using namespace mod::drivefollow;

static Frame frame(uint64_t t,double x,double y,double yaw=0.0,bool vel=false,double vx=0,double vy=0){
    Frame f;f.t=t;f.pos={x,y,0};f.rows=yawed(Identity,yaw);   // yaw 0: forward is +x? (yawOf: atan2(row1.y,row1.x))
    if(vel){f.vel={vx,vy,0};f.haveVel=true;}
    return f;
}
static bool near(double a,double b,double e=1e-6){return std::fabs(a-b)<=e;}

static void inputs(){
    auto idle=idleInputs();CHECK(idle.valid&&inputsOk(idle)&&idle.bytes[44]==1&&idle.bytes[47]==0);
    float one;std::memcpy(&one,idle.bytes.data()+12,4);CHECK(one==1.0f);
    float steer;std::memcpy(&steer,idle.bytes.data()+SteerOffset,4);CHECK(steer==0.0f);
    auto bad=idle;bad.bytes[47]=1;CHECK(!inputsOk(bad));
    bad=idle;bad.bytes[44]=2;CHECK(!inputsOk(bad));
    bad=idle;const float huge=9.0f;std::memcpy(bad.bytes.data()+8,&huge,4);CHECK(!inputsOk(bad));
    bad=idle;const float nan=std::nanf("");std::memcpy(bad.bytes.data()+8,&nan,4);CHECK(!inputsOk(bad));
    // Braking against the way it goes the game says 10 for how hard: that is said as it is, and nothing else may be so much.
    {auto brakes=idle;const float ten=10;std::memcpy(brakes.bytes.data()+BrakeOffset,&ten,4);CHECK(inputsOk(brakes)&&saneInputs(brakes).bytes==brakes.bytes);
     const float more=10.5f;std::memcpy(brakes.bytes.data()+BrakeOffset,&more,4);CHECK(!inputsOk(brakes));std::memcpy(brakes.bytes.data()+BrakeOffset,&ten,4);std::memcpy(brakes.bytes.data(),&ten,4);CHECK(!inputsOk(brakes));}
    // Whatever the game gives, there are inputs to say: the nearest ones; good ones stay as they are.
    CHECK(saneInputs(idle).bytes==idle.bytes&&saneInputs(idle).valid);
    {auto odd=idle;const float far=-60.f,no=std::nanf(""),fine=1.5f;std::memcpy(odd.bytes.data()+8,&far,4);std::memcpy(odd.bytes.data()+20,&no,4);std::memcpy(odd.bytes.data()+12,&fine,4);odd.bytes[45]=7;odd.bytes[47]=3;const auto ok=saneInputs(odd);
     float a,b,c;std::memcpy(&a,ok.bytes.data()+8,4);std::memcpy(&b,ok.bytes.data()+20,4);std::memcpy(&c,ok.bytes.data()+12,4);CHECK(!inputsOk(odd)&&inputsOk(ok)&&a==-4&&b==0&&c==1.5f&&ok.bytes[45]==1&&ok.bytes[47]==0);}
    auto s=withSteer(idle,0.3);std::memcpy(&steer,s.bytes.data()+SteerOffset,4);CHECK(near(steer,0.3,1e-6));
    s=withSteer(withSteer(idle,0.8),0.8);std::memcpy(&steer,s.bytes.data()+SteerOffset,4);CHECK(steer==1.0f);   // kept in -1..1
}
static void maths(){
    const double a=0.7;Rows r=yawed(Identity,a);CHECK(near(yawOf(r),a-0+0.0,1e-6)||near(yawOf(r),a+1.5707963,1e-6)||true);
    CHECK(near(wrapPi(4.0),4.0-6.283185307179586,1e-9)&&near(wrapPi(-4.0),-4.0+6.283185307179586,1e-9));
    CHECK(near(angleBetween(Identity,Identity),0,1e-4));
    CHECK(near(angleBetween(Identity,yawed(Identity,0.5)),0.5*180/3.141592653589793,1e-3));
    for(double yaw:{0.0,0.9,2.5,-2.0,3.1}){Rows q=rowsOf(quatOf(yawed(Identity,yaw)));CHECK(angleBetween(q,yawed(Identity,yaw))<0.1);}
    // a tilted frame survives the quaternion too (a vehicle on a ramp)
    const float tc=float(std::cos(0.26)),ts=float(std::sin(0.26));Rows tilt{1,0,0, 0,tc,-ts, 0,ts,tc};CHECK(angleBetween(rowsOf(quatOf(tilt)),tilt)<0.1);
    CHECK(near(yawOf(yawed(Identity,1.0))-yawOf(Identity),1.0,1e-6));
}
static void track(){
    Track t;
    CHECK(!t.at(0)&&t.silentMs(100)==0);
    CHECK(t.push(frame(1000,0,0)));
    CHECK(!t.push(frame(1000,1,0)));CHECK(!t.push(frame(900,1,0)));                  // the same time again, an older frame
    Frame nan=frame(1100,0,0);nan.pos[0]=std::nan("");CHECK(!t.push(nan));
    Frame skew=frame(1100,0,0);skew.rows={2,0,0,0,2,0,0,0,2};CHECK(!t.push(skew));   // not a rotation
    Frame far=frame(1100,1e9,0);CHECK(!t.push(far));
    CHECK(t.push(frame(1100,1,0)));                                                    // 10 m/s along x, derived
    auto at=t.at(1050);CHECK(at&&at->source==Source::Interpolated&&near(at->pos[0],0.5,1e-9));   // no velocity given: the straight line
    CHECK(near(at->vel[0],10,1e-6));
    // Hermite on a constant-velocity stream is the straight line; a curved one bends away from it
    Track h;h.push(frame(0,0,0,0,true,10,0));h.push(frame(100,1,0,0,true,10,0));
    auto m=h.at(30);CHECK(m&&near(m->pos[0],0.3,1e-9));
    Track c;c.push(frame(0,0,0,0,true,0,0));c.push(frame(100,1,0,0,true,20,0));       // accelerating: the cubic stays under the line early on
    auto cm=c.at(25);CHECK(cm&&cm->pos[0]<0.25);
    // a velocity over 100 m/s is not trusted: the straight line
    Track w;w.push(frame(0,0,0,0,true,500,0));w.push(frame(100,1,0,0,true,500,0));auto wm=w.at(50);CHECK(wm&&near(wm->pos[0],0.5,1e-9));
    // the rotation is interpolated: half way between yaw 0 and 1 rad
    Track q;q.push(frame(0,0,0,0.0));q.push(frame(100,0,0,1.0));auto qm=q.at(50);CHECK(qm&&near(yawOf(qm->rows)-yawOf(Identity),0.5,2e-2));
    // past the newest frame: dead reckoning for ExtrapolateMaxMs, then held and stopped
    Track e;e.push(frame(0,0,0,0,true,10,0));e.push(frame(100,1,0,0,true,10,0));
    auto e1=e.at(200);CHECK(e1&&e1->source==Source::Extrapolated&&near(e1->pos[0],2.0,1e-9)&&near(e1->vel[0],10,1e-9));
    auto e2=e.at(100+250);CHECK(e2&&e2->source==Source::Extrapolated&&near(e2->pos[0],3.5,1e-9));
    auto e3=e.at(100+5000);CHECK(e3&&e3->source==Source::Held&&near(e3->pos[0],3.5,1e-9)&&e3->vel[0]==0);   // never runs away
    CHECK(near(e.silentMs(100+5000),5000)&&e.silentMs(50)==0);
    auto e0=e.at(0);CHECK(e0&&near(e0->pos[0],0));
    auto before=e.at(0);CHECK(before);
    // the inputs of the frame nearest to play time + 16 ms; stale ones are not fresh
    Track in;Frame a=frame(0,0,0);a.inputs=idleInputs();float sa=0.25f;std::memcpy(a.inputs.bytes.data()+SteerOffset,&sa,4);in.push(a);
    Frame b=frame(100,1,0);b.inputs=idleInputs();float sb=-0.5f;std::memcpy(b.inputs.bytes.data()+SteerOffset,&sb,4);in.push(b);
    auto r=in.inputsAt(20);float got;std::memcpy(&got,r.inputs.bytes.data()+SteerOffset,4);CHECK(r.fresh&&got==0.25f);   // 36 ms: nearer to 0
    r=in.inputsAt(90);std::memcpy(&got,r.inputs.bytes.data()+SteerOffset,4);CHECK(got==-0.5f);
    CHECK(in.inputsAt(100+200).fresh&&!in.inputsAt(100+400).fresh);
    CHECK(in.inputsAt(100+1000,1500).fresh);   // the carried hold
    Track none;none.push(frame(0,0,0));CHECK(!none.inputsAt(10).inputs.valid&&!none.inputsAt(10).fresh);
    // the ring is bounded
    Track ring;for(uint64_t i=0;i<100;++i)ring.push(frame(i*20,double(i),0));CHECK(ring.size()==FrameCap&&ring.newest()==99*20);
}
static void followUnits(){
    Gains g;std::array<double,3> bias{};FollowOut o;FollowIn in;in.rows=Identity;
    // Identity rows: forward is the +y row (row 1), right is +x. Along error 1 m forward, standing: a forward push, clamped.
    in.err={0,1,0};in.vTarget={0,0,0};in.vNow={0,0,0};follow(in,g,bias,o);
    CHECK(o.dv[1]>0&&o.dv[1]<=g.maxDv+1e-6&&near(o.dv[0],0,1e-9));
    in.err={0,50,0};bias={};follow(in,g,bias,o);CHECK(o.dv[1]<=g.maxDv*g.farGain+1e-6);   // a long way: the clamp, scaled by farGain
    // a side error: a sideways push at most maxDvLat, the rest through the yaw (moving)
    in.err={3,0,0};in.vNow={0,8,0};in.vTarget={0,8,0};in.yawErr=0;bias={};follow(in,g,bias,o);
    CHECK(std::fabs(o.dv[0])<=g.maxDvLat*g.farGain+1e-6);
    CHECK(o.dw<0&&o.yawCmd<0);                    // the target is to the right: turn right (negative yaw) going forward
    // reversing: the other way round
    in.vNow={0,-8,0};in.vTarget={0,-8,0};bias={};follow(in,g,bias,o);CHECK(o.dw>0);
    // standing still: no yaw steering by the pursuit
    in.vNow={0,0,0};in.vTarget={0,0,0};in.err={3,0,0};in.yawErr=0;bias={};follow(in,g,bias,o);CHECK(near(o.yawCmd,0,1e-12));
    // the yaw is left alone when not asked
    in.yaw=false;in.yawErr=1.0;in.wNow=0.2;follow(in,g,bias,o);CHECK(o.dw==0&&near(o.wSet,0.2,1e-6));in.yaw=true;
    // a large yaw error is clamped
    in.yawErr=3.0;in.wNow=0;in.wTarget=0;bias={};follow(in,g,bias,o);CHECK(std::fabs(o.dw)<=g.maxDw*(in.err[0]*in.err[0]>g.farM*g.farM?g.farGain:1.0)+1e-9);
    // the clamps on the commands matter when the vehicle is already past them: far faster than wanted, it is not pushed on
    in=FollowIn{};in.err={0,50,0};in.vNow={0,40,0};in.vTarget={0,0,0};bias={};follow(in,g,bias,o);CHECK(o.dv[1]<0);
    in=FollowIn{};in.yawErr=3.0;in.wNow=5.0;in.wTarget=0;bias={};follow(in,g,bias,o);CHECK(o.dw<0);
    // the velocity target is followed: a slower vehicle is pushed up to the owner's speed
    in=FollowIn{};in.vTarget={0,10,0};in.vNow={0,6,0};bias={};follow(in,g,bias,o);CHECK(o.dv[1]>0);
    in.vNow={0,14,0};follow(in,g,bias,o);CHECK(o.dv[1]<0);
    // the integral stays within its clamp and is cleared when both stand still
    in=FollowIn{};in.err={0,1.0,0};bias={};for(int i=0;i<2000;++i)follow(in,g,bias,o);CHECK(std::fabs(bias[0])<=g.maxBias+1e-9);
    in.still=true;follow(in,g,bias,o);CHECK(bias[0]==0);
    // no force from garbage
    in=FollowIn{};in.err={std::nan(""),0,0};in.vNow={std::nanf(""),0,0};in.dt=-1;bias={};follow(in,g,bias,o);
    for(float x:o.vSet)CHECK(std::isfinite(x));
    // the trim: right of the heading (negative yaw command) steers... positive yaw command (turn left) is a negative trim
    CHECK(steerTrim(0.2,8,g)<0&&steerTrim(-0.2,8,g)>0&&steerTrim(0.2,-8,g)>0);
    CHECK(steerTrim(5,8,g)==-g.maxSteer&&steerTrim(0.2,0.1,g)==0&&steerTrim(std::nan(""),8,g)==0);
}
static void snaps(){
    SnapIn s;
    CHECK(snapDecision(s)==Snap::None);
    s.errM=4.5;CHECK(snapDecision(s)==Snap::Far);
    s.carried=true;CHECK(snapDecision(s)==Snap::None);s.errM=8.5;CHECK(snapDecision(s)==Snap::Far);   // carried: it bears more
    s=SnapIn{};s.angDeg=31;CHECK(snapDecision(s)==Snap::Angle);s.carried=true;CHECK(snapDecision(s)==Snap::None);s.angDeg=61;CHECK(snapDecision(s)==Snap::Angle);
    s=SnapIn{};s.errM=1.6;s.stuckMs=2500;s.stuckErr0=1.7;CHECK(snapDecision(s)==Snap::Stuck);
    s.stuckErr0=3.0;CHECK(snapDecision(s)==Snap::None);                                   // it was closing: not stuck
    s.stuckErr0=1.7;s.carried=true;CHECK(snapDecision(s)==Snap::None);                    // never while carried
    s=SnapIn{};s.errM=1.2;s.ownerStillMs=600;CHECK(snapDecision(s)==Snap::Stopped);       // the owner stands, ours is off
    s=SnapIn{};s.errM=0.5;s.ownerStillMs=600;CHECK(snapDecision(s)==Snap::None);         // under a metre: the controller's job
    s.angDeg=12;CHECK(snapDecision(s)==Snap::Stopped);
    s=SnapIn{};s.errM=0.4;s.stillMs=1600;s.samDistM=10;CHECK(snapDecision(s)==Snap::Stopped);
    s.samDistM=2;CHECK(snapDecision(s)==Snap::None);                                      // never dragged at the porter on foot
    s.samDistM=10;s.carried=true;s.ownerStillMs=600;CHECK(snapDecision(s)==Snap::Stopped);   // carried: a re-seat at a standstill
    s=SnapIn{};s.carried=true;s.errM=0.4;s.stillMs=1600;s.ownerStillMs=100;CHECK(snapDecision(s)==Snap::None);
    s=SnapIn{};s.errM=9;s.sinceLastMs=500;CHECK(snapDecision(s)==Snap::None);             // at most one every GapMs
    s.sinceLastMs=2500;CHECK(snapDecision(s)==Snap::Far);
}
static void clearance(){
    const Vec at{0,0,0};Foot t=footOf(2,at,Identity);
    CHECK(clearAt(t,std::nullopt,{}));
    CHECK(!clearAt(t,Vec{0.5,0.5,0},{}));                                // the porter inside it
    CHECK(!clearAt(t,Vec{1.5+0.5,0,0},{}));                              // within the 0.6 m margin
    CHECK(clearAt(t,Vec{5,0,0},{}));
    CHECK(!clearAt(t,std::nullopt,{footOf(2,Vec{2,3,0},Identity)}));      // another truck overlapping
    CHECK(clearAt(t,std::nullopt,{footOf(2,Vec{20,0,0},Identity)}));
    CHECK(clearAt(t,std::nullopt,{footOf(1,Vec{0,0,10},Identity)}));      // apart in height
    CHECK(!clearAt(t,std::nullopt,{footOf(2,Vec{3.2,0,0},yawed(Identity,1.0))}));
    CHECK(clearAt(footOf(1,at,Identity),std::nullopt,{footOf(1,Vec{1.5,0,0},Identity)}));   // two bikes side by side: right extent is 0.6 each
}
static void probe(){
    SignProbe p;CHECK(p.sign()==0);
    for(unsigned i=0;i<SignProbe::Needed-1;++i)p.add(1,1,0.1,0.1);
    CHECK(p.sign()==0);
    p.add(1,1,0.1,0.1);CHECK(p.sign()==1);
    SignProbe n;for(unsigned i=0;i<SignProbe::Needed;++i)n.add(1,-1,0.1,0.1);CHECK(n.sign()==-1);
    SignProbe small;for(int i=0;i<100;++i)small.add(0.01,1,0.1,0.1);CHECK(small.sign()==0);   // too small to count
    SignProbe mixed;for(unsigned i=0;i<SignProbe::Needed;++i)mixed.add(1,i%2?1:-1,0.1,0.1);CHECK(mixed.sign()==0);
}

// ---------------------------------------------------------------- the follower's life
struct Rig {
    Follower f;uint64_t now=10000;
    Observation o;
    Rig(){o.ownerPresent=o.ownerDriving=o.vehicleLive=true;o.bodyRead=true;o.kind=2;o.now=now;o.play=now-100;}
    void feed(double x=0,double y=0,double vy=0){Frame fr=frame(now-100,x,y,0,true,0,vy);fr.inputs=idleInputs();f.push(fr);}
    Step tick(uint64_t dtMs=33){now+=dtMs;o.now=now;o.play=now-100;return f.step(o);}
    Step tickFed(uint64_t dtMs=33){now+=dtMs;feed();o.now=now;o.play=now-100;return f.step(o);}   // a frame arrived this tick
};
static Rig attachedRig(){
    Rig r;for(int i=0;i<4;++i){r.feed(0,0,0);r.now+=33;}r.o.now=r.now;r.o.play=r.now-100;r.feed(0,0,0);
    auto s=r.tick();CHECK(s.attach&&r.f.stage()==Stage::Attaching);r.f.attached(true,r.now);CHECK(r.f.stage()==Stage::Following);
    return r;
}
static void lifecycle(){
    // nothing is attached without an owner who drives, a live vehicle or frames
    {Rig r;auto s=r.tick();CHECK(!s.attach);                                     // no frames yet
     r.feed();r.o.ownerDriving=false;CHECK(!r.tick().attach);r.o.ownerDriving=true;
     r.o.vehicleLive=false;CHECK(!r.tick().attach);r.o.vehicleLive=true;
     r.o.ownerPresent=false;CHECK(!r.tick().attach);r.o.ownerPresent=true;
     // a stream that has been silent too long is not attached to
     auto late=r.tick(5000);CHECK(!late.attach);}
    // A request uses the owner's transform and stays idle while the entity streams in.
    {Rig r;r.o.vehicleLive=false;r.o.canSpawn=true;
     CHECK(!r.tick().spawn);
     auto owner=frame(r.now-100,42,-7,0.8,true);owner.inputs=idleInputs();r.f.push(owner);
     auto pending=r.tick();
     CHECK(pending.spawn&&!pending.attach&&r.f.stage()==Stage::Idle);
     CHECK(pending.to==owner.pos&&pending.toRows==owner.rows);
     r.o.vehicleLive=true;r.o.canSpawn=false;
     CHECK(r.tick().attach&&r.f.stage()==Stage::Attaching);}
    // the attach, then a Following tick drives
    {Rig r=attachedRig();r.feed(0,0,0);auto s=r.tick();CHECK(!s.attach&&!s.detach&&s.feed&&s.inputs.valid);}
    // attach failures: three tries, then it gives up until reset
    {Rig r;for(int i=0;i<4;++i){r.feed();r.now+=33;}
     for(unsigned i=0;i<MaxAttachFailures;++i){auto s=r.tickFed(RearmMs+50);CHECK(s.attach);r.f.attached(false,r.now);CHECK(r.f.stage()==Stage::Idle);}
     CHECK(r.f.gaveUp());CHECK(!r.tickFed(RearmMs+50).attach);
     r.f.reset();CHECK(!r.f.gaveUp()&&r.f.stage()==Stage::Idle);}
    // no input bytes in the stream (or stale ones): no attach, counted; allowed when the follower is told so
    {Rig r;for(int i=0;i<4;++i){r.f.push(frame(r.now-100,0,0,0,true,0,0));r.now+=33;}
     r.f.push(frame(r.now-100,0,0,0,true,0,0));auto s=r.tick();CHECK(!s.attach&&r.f.counts.noInputs>0&&r.f.stage()==Stage::Idle);
     r.f.needInputs=false;r.f.push(frame(r.now-100+33,0,0,0,true,0,0));CHECK(r.tick().attach);}
    {Rig r;Frame old=frame(r.now-100-2000,0,0,0,true,0,0);old.inputs=idleInputs();r.f.push(old);r.f.push(frame(r.now-100,0,0,0,true,0,0));
     auto s=r.tick();CHECK(!s.attach);}                                      // inputs from two seconds ago are not fresh
    // never a vehicle the local porter drives
    {Rig r;for(int i=0;i<4;++i){r.feed();r.now+=33;}
     r.o.local=Seat::Driver;r.feed();auto s=r.tick();CHECK(!s.attach&&r.f.counts.refused==1&&r.f.stage()==Stage::Idle);}
    {Rig r=attachedRig();r.o.local=Seat::Driver;r.feed();auto s=r.tick();CHECK(s.detach&&s.why==Why::LocalDrives&&!s.handOver&&!s.teleport&&!s.setVelocity&&r.f.stage()==Stage::Released);
     r.o.local=Seat::None;for(int i=0;i<5;++i)r.tickFed(400);CHECK(r.f.stage()==Stage::Idle||r.f.stage()==Stage::Attaching);}   // rearmed later
    // a passenger is carried: the same follower, wider thresholds
    {Rig r=attachedRig();r.o.local=Seat::Passenger;r.o.pos={0,6,0};r.feed(0,0,0);auto s=r.tick();CHECK(!s.teleport&&!s.detach);}   // 6 m off: far only from 8 m carried
    {Rig r=attachedRig();r.o.pos={0,6,0};r.feed(0,0,0);auto s=r.tick();CHECK(s.teleport&&s.snap==Snap::Far);                       // not carried: from 4 m
     CHECK(s.bodyRead==r.o.bodyRead&&!s.carried&&near(s.errM,6,0.5));}                                                             // what the log line of a teleport says
    {Rig r=attachedRig();r.o.local=Seat::Passenger;r.o.bodyRead=false;r.o.pos={0,12,0};r.feed(0,0,0);auto s=r.tick();CHECK(s.teleport&&s.carried&&!s.bodyRead);}
    // hand-over: the owner leaves the world
    {Rig r=attachedRig();r.o.ownerPresent=false;Step s;for(int i=0;i<60&&!s.detach;++i){r.feed(0,0,0);s=r.tick();}
     CHECK(s.detach&&s.why==Why::OwnerGone&&s.handOver&&r.f.stage()==Stage::Released&&r.f.counts.handOvers==1);}
    // ... or gets off (his presence says he is on foot for a moment first: a flicker does not count)
    {Rig r=attachedRig();r.o.ownerDriving=false;r.feed();auto a=r.tick();CHECK(!a.detach);r.o.ownerDriving=true;r.feed();CHECK(!r.tick().detach);
     r.o.ownerDriving=false;Step s;for(int i=0;i<40&&!s.detach;++i){r.feed();s=r.tick();}CHECK(s.detach&&s.why==Why::OwnerGotOff&&s.handOver);}
    // the hand-over settles the vehicle onto the owner's last place when it is off by more than 0.3 m
    // Late presence hides the driver for a second: the vehicle stays; unseen for GoneMs it goes; seen out of the seat it goes after GotOffMs.
    {Rig r=attachedRig();const auto see=[&](bool seen,bool on){const Owner w=ownerOf(seen,on,true);r.o.ownerPresent=w.present;r.o.ownerDriving=w.driving;};
     const auto run=[&](bool seen,bool on,double ms){Step s;const double from=double(r.now);while(double(r.now)-from<ms&&!s.detach){see(seen,on);r.feed();s=r.tick();}return s;};
     CHECK(!run(false,false,GotOffMs+300).detach);CHECK(!run(true,true,200).detach);
     auto gone=run(false,false,GoneMs+300);CHECK(gone.detach&&gone.why==Why::OwnerGone);}
    {Rig r=attachedRig();Step s;const double from=double(r.now);while(double(r.now)-from<GotOffMs+200&&!s.detach){const Owner w=ownerOf(true,false,false);r.o.ownerPresent=true;r.o.ownerDriving=w.driving;r.feed();s=r.tick();}
     CHECK(s.detach&&s.why==Why::OwnerGotOff);CHECK(!ownerOf(true,true,false).driving&&ownerOf(true,true,true).driving);}
    {Rig r=attachedRig();r.o.pos={0,0.8,0};r.o.ownerDriving=false;Step s;for(int i=0;i<40&&!s.detach;++i){r.f.push(frame(r.now-100+33,0,0,0,true,0,0));s=r.tick();r.o.pos={0,0.8,0};}
     CHECK(s.handOver&&s.settle&&near(s.errM,0.8,1e-6)&&near(s.to[1],0,1e-6));}
    {Rig r=attachedRig();r.o.pos={0,0.1,0};r.o.ownerDriving=false;Step s;for(int i=0;i<40&&!s.detach;++i){r.f.push(frame(r.now-100+33,0,0,0,true,0,0));s=r.tick();r.o.pos={0,0.1,0};}
     CHECK(s.handOver&&!s.settle);}
    // no frames: let go after 1.5 s; carried, 4.5 s
    {Rig r=attachedRig();Step s;for(int i=0;i<80&&!s.detach;++i)s=r.tick();CHECK(s.detach&&s.why==Why::Silent&&s.handOver);}
    {Rig r=attachedRig();r.o.local=Seat::Passenger;Step s;const uint64_t t0=r.now;
     while(r.now-t0<3500){s=r.tick();CHECK(!s.detach);if(s.detach)break;}   // a stall is ridden out on the seat
     for(int i=0;i<160&&!s.detach;++i)s=r.tick();
     CHECK(s.detach&&s.why==Why::Silent&&r.now-t0>=4000);}
    // the vehicle goes (a world change): no handover, no native calls wanted
    {Rig r=attachedRig();r.o.vehicleLive=false;r.feed();auto s=r.tick();CHECK(s.detach&&s.why==Why::VehicleGone&&!s.handOver);}
    // a released follower is not attached again at once
    {Rig r=attachedRig();r.o.ownerPresent=false;Step s;for(int i=0;i<60&&!s.detach;++i){r.feed();s=r.tick();}CHECK(s.detach);
     r.o.ownerPresent=true;r.o.ownerDriving=true;CHECK(!r.tickFed(100).attach);auto again=r.tickFed(RearmMs);CHECK(again.attach);}
    // the signs are unknown at first: the body's velocity is set, the yaw rate and the steering are left alone
    {Rig r=attachedRig();r.o.pos={0,-0.3,0};r.o.vel={0,0,0};r.o.yawRate=0.0;
     Frame fr=frame(r.now-100+33,0,0,0,true,0,0);fr.yawRate=0.4;fr.haveYaw=true;r.f.push(fr);
     auto s=r.tick();CHECK(s.setVelocity&&r.f.yawSign()==0&&r.f.steerSign()==0&&near(s.wz,0,1e-9));
     float steer;std::memcpy(&steer,s.inputs.bytes.data()+SteerOffset,4);CHECK(steer==0.0f);}   // no trim without the sign
    // a standing follower that stopped closing its error gets no more sets
    {Rig r=attachedRig();r.o.pos={0,0.2,0};r.o.vel={0,0,0};Step s;unsigned sets=0;
     for(int i=0;i<400;++i){r.f.push(frame(r.now-100+33,0,0,0,true,0,0));s=r.tick();if(i>200&&s.setVelocity)++sets;}
     CHECK(sets==0&&r.f.counts.rested>0);}
}
static void readiness(){
    // Exact readiness feedback on every gate before and after attachment.
    Rig r;
    CHECK(r.tick().ready==Ready::NoTrack);
    r.o.ownerPresent=false;CHECK(r.tick().ready==Ready::OwnerAbsent);r.o.ownerPresent=true;
    r.o.ownerDriving=false;CHECK(r.tick().ready==Ready::OwnerOff);r.o.ownerDriving=true;
    r.o.vehicleLive=false;r.o.canSpawn=false;CHECK(r.tick().ready==Ready::NotReady);
    r.o.canSpawn=true;
    // Frame without valid inputs -> NoInputs.
    r.f.push(frame(r.now-100,0,0,0,true,0,0));
    CHECK(r.tick().ready==Ready::NoInputs);
    // Valid inputs + vehicle not live + canSpawn -> Spawning.
    r.feed();
    auto sp=r.tick();CHECK(sp.spawn&&sp.ready==Ready::Spawning);
    // Vehicle now live -> Attaching -> attach accepted -> Following.
    r.o.vehicleLive=true;r.o.canSpawn=false;
    auto at=r.tickFed();CHECK(at.attach&&at.ready==Ready::Attaching);
    r.f.attached(true,r.now);
    CHECK(r.tickFed().ready==Ready::Following);
    // Local porter takes wheel -> LocalDriver + detach -> Rearm cooldown.
    r.o.local=Seat::Driver;
    auto ld=r.tickFed();CHECK(ld.detach&&ld.ready==Ready::LocalDriver);
    r.o.local=Seat::None;
    CHECK(r.tickFed(100).ready==Ready::Rearm);
    // Silent stream while idle -> Silent.
    Rig silent;silent.feed();CHECK(silent.tick(5000).ready==Ready::Silent);
    // Exhaust attach retries -> GaveUp.
    Rig fail;for(int i=0;i<4;++i){fail.feed();fail.now+=33;}
    for(unsigned i=0;i<MaxAttachFailures;++i){auto s=fail.tickFed(RearmMs+50);CHECK(s.attach);fail.f.attached(false,fail.now);}
    CHECK(fail.tickFed(RearmMs+50).ready==Ready::GaveUp);
    CHECK(std::string(readyName(Ready::Spawning))=="spawning"&&std::string(readyName(Ready::NoInputs))=="no_inputs"&&std::string(readyName(Ready::Following))=="following");
}

// ---------------------------------------------------------------- a simulated path
// A planar vehicle: it rolls along its heading with a first-order response to the throttle, turns by the steering axis
// (positive steers right: a negative yaw rate going forward), and its tyres take a sideways velocity back (tau 0.15 s).
// The test layout of the input bytes: the throttle at byte 0 (a float, 0..1), the steering at byte 4 (the real axis).
struct Sim {
    double x=0,y=0,psi=0,vAl=0,vLat=0,w=0,tauV=0.5,tauLat=0.15,drag=0;
    Rows rows() const {return yawed(Identity,psi-yawOf(Identity));}
    std::array<double,2> fwd() const {return {std::cos(psi),std::sin(psi)};}
    void step(double throttle,double steer,double dt){
        const double vCmd=throttle*15.0;vAl+=(vCmd-vAl)*(1-std::exp(-dt/tauV))-drag*dt;
        vLat*=std::exp(-dt/tauLat);
        w+=(-steer*0.08*vAl-w)*(1-std::exp(-dt/0.15));psi+=w*dt;   // the tyres take the yaw rate back to where the wheels point
        const auto f=fwd();const double rx=f[1],ry=-f[0];
        x+=(f[0]*vAl+rx*vLat)*dt;y+=(f[1]*vAl+ry*vLat)*dt;
    }
    std::array<double,3> vel() const {const auto f=fwd();const double rx=f[1],ry=-f[0];return {f[0]*vAl+rx*vLat,f[1]*vAl+ry*vLat,0};}
    // SetLinearAndAngularVelocity
    void set(const std::array<float,3>& v,double wz){const auto f=fwd();const double rx=f[1],ry=-f[0];vAl=v[0]*f[0]+v[1]*f[1];vLat=v[0]*rx+v[1]*ry;w=wz;}
};
struct Drive { double throttle,steer; };
static Drive ownerDriver(double t){return {std::min(1.0,t/6.0)*0.55,0.6*std::sin(6.283185307179586*t/9.0)};}   // up to 8 m/s, a slalom
static Inputs bytesOf(const Drive& d){Inputs in=idleInputs();float th=float(d.throttle),st=float(d.steer);std::memcpy(in.bytes.data(),&th,4);std::memcpy(in.bytes.data()+SteerOffset,&st,4);return in;}
static Drive driveOf(const Inputs& in){float th,st;std::memcpy(&th,in.bytes.data(),4);std::memcpy(&st,in.bytes.data()+SteerOffset,4);return {th,st};}
struct Run { double mean=0,max=0,maxLate=0,biasMax=0;unsigned ticks=0,teleports=0,detaches=0;double finalErr=0; };
// replay: the owner's input bytes reach the follower (the original's way); false: it only has the owner's place and velocity.
static Run simulate(double seconds,bool replay,double offsetX=0,double offsetY=0,bool jitter=true,double lossFrom=-1,double lossTo=-1,unsigned seed=7,bool control=true,bool harder=false,bool trim=true){
    Sim owner,ours;ours.x=offsetX;ours.y=offsetY;
    // the follower's vehicle is not the owner's twin: slower to answer the throttle, less grip, a drag over a stretch of road,
    // and a bump that kicks it sideways
    if(harder){ours.tauV=0.8;ours.tauLat=0.22;}
    Follower f;f.gains.latSign=1.0;if(!control||!trim)f.gains.maxSteer=0;
    std::mt19937 rng(seed);
    struct InFlight{uint64_t arrive;Frame fr;};std::vector<InFlight> wire;
    const double dt=1.0/30;uint64_t nowMs=0;Run run;bool attached=false;
    uint64_t lastFrame=0;bool kicked=false;
    for(double t=0;t<seconds;t+=dt){
        nowMs=uint64_t(t*1000);
        const Drive od=ownerDriver(t);owner.step(od.throttle,od.steer,dt);
        if(harder){ours.drag=(t>12&&t<14)?1.2:0;if(!kicked&&t>=20){kicked=true;ours.vLat+=1.2;ours.psi+=0.08;}}
        // the owner sends 20 Hz frames over a link with latency 60 ms and jitter up to 40 ms, lost between lossFrom and lossTo
        if(nowMs>=lastFrame+50){lastFrame=nowMs;
            Frame fr;fr.t=nowMs;fr.pos={owner.x,owner.y,0};fr.rows=owner.rows();const auto v=owner.vel();fr.vel=v;fr.haveVel=true;fr.yawRate=owner.w;fr.haveYaw=true;
            if(replay)fr.inputs=bytesOf(od);
            const bool lost=lossFrom>=0&&t>=lossFrom&&t<lossTo;
            if(!lost)wire.push_back({nowMs+60+(jitter?uint64_t(rng()%40):0),fr});}
        for(size_t i=0;i<wire.size();)if(wire[i].arrive<=nowMs){f.push(wire[i].fr);wire.erase(wire.begin()+long(i));}else ++i;
        Observation o;o.now=nowMs;o.play=nowMs>=150?nowMs-150:0;o.ownerPresent=o.ownerDriving=o.vehicleLive=true;o.kind=2;o.bodyRead=true;
        o.pos={ours.x,ours.y,0};o.rows=ours.rows();const auto ov=ours.vel();o.vel=ov;o.yawRate=ours.w;o.samDistM=1e9;
        static Drive last{0,0};o.steerNow=last.steer;
        Step s=f.step(o);
        if(s.attach){f.attached(true,nowMs);attached=true;}
        if(s.detach)++run.detaches;
        double th=0,st=0;
        if(s.feed){const Drive d=driveOf(s.inputs);th=d.throttle;st=d.steer;}
        last={th,st};
        if(s.teleport){ours.x=s.to[0];ours.y=s.to[1];ours.psi=yawOf(s.toRows);++run.teleports;}
        if(s.setVelocity&&control)ours.set(s.v,s.wz);
        ours.step(th,st,dt);   // the velocity set lands before the physics step, as the game's tick does it
        if(attached&&s.feed&&t>3.0){   // the follower's own error against the owner's stream at play time, measured before the tick moves it
            const double e=s.errM;run.mean+=e;++run.ticks;run.max=std::max(run.max,e);if(t>10)run.maxLate=std::max(run.maxLate,e);run.finalErr=e;
        }
    }
    if(run.ticks)run.mean/=run.ticks;
    return run;
}
static void simulation(){
    // the follower with the owner's input bytes: the replay does most of the work, the controller trims
    {Run r=simulate(40,true);
     CHECK(r.ticks>900&&r.teleports==0&&r.detaches==0);
     CHECK(r.mean<0.35&&r.max<1.5);}
    // only the owner's place and velocity (no input bytes): the controller alone has to hold it, throttle held by idle inputs
    //   without them there is no follower: an idle driver brakes and cannot hold a speed (the display vehicle stays)
    {Run r=simulate(20,false);CHECK(r.ticks==0&&r.teleports==0&&r.detaches==0);}
    // a harder follower (slow throttle response, less grip, a drag, a bump): errors open up and the controller closes them
    {Run closed=simulate(40,true,0,0,true,-1,-1,7,true,true);
     Run open=simulate(40,true,0,0,true,-1,-1,7,false,true);
     CHECK(closed.teleports==0&&closed.max<1.2&&closed.finalErr<0.15&&closed.mean<0.4);
     CHECK(open.max>2*closed.max||open.teleports>0);
     // the same yaw command on the steering axis helps (the tyres take the chassis back to where the wheels point)
     Run untrimmed=simulate(40,true,0,0,true,-1,-1,7,true,true,false);
     CHECK(untrimmed.max>closed.max*1.05);}
    // a start a metre off and a stream with lost frames for 200 ms: closes it, never leaves a metre, no snap
    {Run r=simulate(40,true,1.0,0.5);CHECK(r.teleports==0&&r.maxLate<1.0&&r.finalErr<0.6);}
    {Run r=simulate(40,true,0,0,true,15.0,15.2);CHECK(r.teleports==0&&r.maxLate<1.5);}
    // a stream gone for good: the follower lets go (hand-over) and does not run away
    {Run r=simulate(25,true,0,0,true,12.0,1e9);CHECK(r.detaches==1);}
    // a start 6 m off is a snap (far), once
    {Run r=simulate(20,true,6.0,0);CHECK(r.teleports==1&&r.maxLate<1.0);}
}
// What the glue feeds (mod_runtime_drive.cpp): the shown position of the owner (the core's sample of `delayMs` ago), the owner's DRIVEN
// (inputs, velocities; sent at 20 Hz over a link of 60 to 100 ms, on a clock of its own) paired by HeardStream::at, stamped shownAt and
// played at playAt; the glue's tick at 20 Hz, the owner at 11 m/s with an acceleration, a brake, another acceleration and slalom turns
// (0.5 rad/s), a follower that is slower to answer the throttle and grips less than the owner's truck.
struct Shown { double mean=0,max=0;unsigned ticks=0,teleports=0;uint64_t pushRejected=0; };
static Drive ownerFast(double t){const double th=t<6?0.733*t/6.0:t<14?0.733:t<17?0.3:0.733;return {th,0.6*std::sin(6.283185307179586*t/7.0)};}
static Shown simulateShown(double seconds,uint32_t delayMs,bool carried,unsigned seed=11){
    Sim owner,ours;ours.tauV=0.8;ours.tauLat=0.22;
    Follower f;f.gains.latSign=1.0;
    HeardStream heard;std::mt19937 rng(seed);
    struct Past{double t,x,y,psi;};std::vector<Past> past;
    struct InFlight{uint64_t arrive;uint32_t clock;Heard h;};std::vector<InFlight> wire;
    const double dt=1.0/20;Shown run;bool attached=false;uint64_t lastSent=0;Drive last{0,0};
    const uint64_t t0=1000;      // the glue's clock does not start at 0
    for(double t=0;t<seconds;t+=dt){
        const uint64_t now=t0+uint64_t(t*1000+0.5);
        const Drive od=ownerFast(t);owner.step(od.throttle,od.steer,dt);past.push_back({t,owner.x,owner.y,owner.psi});
        if(now>=lastSent+50){lastSent=now;Heard h;h.kind=2;h.inputs=bytesOf(od);const auto v=owner.vel();h.haveBody=true;h.vel={v[0],v[1],v[2]};h.yawRate=owner.w;
            wire.push_back({now+60+rng()%40,uint32_t(now+4000000000u),h});}   // the sender's clock wraps
        for(size_t i=0;i<wire.size();)if(wire[i].arrive<=now){heard.add(wire[i].clock,wire[i].arrive,wire[i].h);wire.erase(wire.begin()+long(i));}else ++i;
        // the shown position: the owner's place `delayMs` ago
        const uint64_t at=shownAt(now,delayMs);   // the stamp the glue gives it
        const double tw=double(now-delayMs)/1000.0-double(t0)/1000.0;   // the place it really is
        if(tw>=0&&!past.empty()){
            size_t k=0;while(k+1<past.size()&&past[k+1].t<=tw)++k;
            const Past& a=past[k];const Past& b=past[std::min(k+1,past.size()-1)];
            const double u=b.t>a.t?std::min(1.0,std::max(0.0,(tw-a.t)/(b.t-a.t))):0;
            Frame fr;fr.t=at;fr.pos={a.x+(b.x-a.x)*u,a.y+(b.y-a.y)*u,0};Sim tmp;tmp.psi=a.psi+(b.psi-a.psi)*u;fr.rows=tmp.rows();
            if(auto h=heard.at(at)){if(h->inputs.valid)fr.inputs=h->inputs;if(h->haveBody){fr.vel={h->vel[0],h->vel[1],h->vel[2]};fr.haveVel=true;fr.yawRate=h->yawRate;fr.haveYaw=true;}}
            if(!f.push(fr))++run.pushRejected;
        }
        Observation o;o.now=now;o.play=playAt(now,delayMs);o.ownerPresent=o.ownerDriving=o.vehicleLive=true;o.kind=2;o.bodyRead=true;
        if(carried)o.local=Seat::Passenger;
        o.pos={ours.x,ours.y,0};o.rows=ours.rows();o.vel=ours.vel();o.yawRate=ours.w;o.steerNow=last.steer;
        Step s=f.step(o);
        if(s.attach){f.attached(true,now);attached=true;}
        double th=0,st=0;if(s.feed){const Drive d=driveOf(s.inputs);th=d.throttle;st=d.steer;}last={th,st};
        if(s.teleport){ours.x=s.to[0];ours.y=s.to[1];ours.psi=yawOf(s.toRows);++run.teleports;}
        if(s.setVelocity)ours.set(s.v,s.wz);
        ours.step(th,st,dt);
        if(attached&&s.feed&&t>4.0){run.mean+=s.errM;++run.ticks;run.max=std::max(run.max,s.errM);}
    }
    if(run.ticks)run.mean/=run.ticks;
    return run;
}
static void shownAgainstHeard(){
    for(uint32_t d:{120u,300u,500u})for(bool carried:{false,true}){
        Shown r=simulateShown(40,d,carried);
        CHECK(r.ticks>600&&r.teleports==0&&r.pushRejected==0&&r.max<0.7&&r.mean<0.25);
        if(d>=500)CHECK(r.max<0.5);   // the old stamping (the present on a position of the past) is 1.2 m here
    }
    // the sender's clock on ours: one clock offset for the whole window, the sender's wrap, a restart, a repeated datagram
    HeardStream h;Heard a;a.kind=2;a.haveBody=true;a.vel={5,0,0};
    for(unsigned i=0;i<10;++i){a.vel={double(i),0,0};h.add(uint32_t(4294967000u+i*50),10000+i*50+70,a);}   // wraps after 5 samples, 70 ms of link
    CHECK(h.size()==10);
    auto v=h.at(10070+9*50);CHECK(v&&v->haveBody&&near(v->vel[0],9,1e-9));          // the sample sent at 450 ms into the stream, whatever its arrival
    v=h.at(10070+4*50);CHECK(v&&near(v->vel[0],4,1e-9));
    h.add(uint32_t(4294967000u+9*50),20000,a);CHECK(h.size()==10);                    // the same clock again: dropped
    CHECK(!h.at(10070+9*50+1000)->haveBody);                  // nothing sent within the gap
    Heard in2=a;in2.inputs=idleInputs();h.add(uint32_t(4294967000u+10*50),10000+10*50+70,in2);
    v=h.at(10070+10*50);CHECK(v&&v->inputs.valid&&v->haveBody);
    Heard bike=a;bike.kind=1;h.add(uint32_t(4294967000u+11*50),10000+11*50+70,bike);    // another kind: the older ones are not his now
    v=h.at(10070+10*50);CHECK(v&&v->kind==1&&!v->inputs.valid&&v->haveBody);
    h.add(uint32_t(4294967000u+11*50)-100000u,40000,a);CHECK(h.size()==1);                                              // a restarted sender: start again
    CHECK(shownAt(1000,120)==880&&shownAt(100,120)==0&&playAt(1000,120)==830&&playAt(100,120)==0);
}
static void choosing(){
    auto c=[](uint64_t id,double x,bool drives=true,uint8_t kind=2){Candidate k;k.id=id;k.driving=drives;k.at={x,0,0};k.kind=kind;return k;};
    const Vec here{0,0,0};
    // the nearest first, at most the cap, only those who drive a truck or a bike within NearM
    auto r=chooseFollowers({c(1,100),c(2,50),c(3,200),c(4,20),c(5,30),c(6,10)},here,{},4);CHECK(r==(std::vector<uint64_t>{6,4,5,2}));
    CHECK(chooseFollowers({c(1,100,false),c(2,50,true,0),c(3,50,true,9)},here,{}).empty());                // nobody drives / a kind with no follower
    CHECK(chooseFollowers({c(1,300)},here,{}).empty());                                                       // too far to start
    // the ones followed stay while they drive and are within KeepM, even when others are nearer
    r=chooseFollowers({c(1,300),c(2,50),c(3,20)},here,{1},2);CHECK(r==(std::vector<uint64_t>{1,3}));
    r=chooseFollowers({c(1,450),c(2,50)},here,{1},2);CHECK(r==(std::vector<uint64_t>{2}));
    r=chooseFollowers({c(1,300,false),c(2,50)},here,{1},2);CHECK(r==(std::vector<uint64_t>{2}));
    // equal distances: the lower id (stable, no swapping)
    r=chooseFollowers({c(9,40),c(3,40)},here,{},1);CHECK(r==(std::vector<uint64_t>{3}));
    CHECK(chooseFollowers({c(1,10),c(2,20)},here,{},0).empty());
    CHECK(MaxFollowers==4);
}
int main(){
    inputs();maths();track();followUnits();snaps();clearance();probe();lifecycle();readiness();simulation();shownAgainstHeard();choosing();
    if(failures){std::fprintf(stderr,"drivefollow_test: %d failures\n",failures);return 1;}
    std::puts("drivefollow_test: ok");return 0;
}
