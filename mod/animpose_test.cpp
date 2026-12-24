// The SkinnedModel animate hook (animpose.h) over a fake game: the detour writes only registered models and only after
// its checks (vtable, entity, pose header, layout, whole pose on the board), applies the fit's hips ratio, the fade weight,
// the rig and a latched body's translations; removal waits for a detour that is inside; forced updates only when the game
// has not animated a model and the porter is awake; the install is refused on a pin that differs. Each protection has a
// MUTANT_ANIMPOSE_* macro this test must fail on (Makefile animpose-test).
#include "animpose.h"
#include "codepatch_fake.h"
#include "fakexbox.h"
#include "skeleton.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <thread>
#include "../common/test_support.h"
using namespace mod;
namespace ap=mod::animpose;
namespace {
constexpr uint64_t Base=0x200000,Vt=0x7ff600001000ull,Skel=0x9000;
constexpr unsigned J=77;
constexpr uint64_t LocalAt=0x10000,MatAt=0x18000,Stride=0x8000;   // per model: its own joints and matrices

struct Rec {float q[4],t[4],s[4];};
// The fake game: one flat memory; the model structures are put into it by model().
struct Game {
    std::vector<uint8_t> m=std::vector<uint8_t>(0x80000);
    bool deny=false;int failReadsAfter=-1;unsigned reads=0;
    std::atomic<bool> block{false},entered{false};
    std::vector<uint64_t> matrices,bounds,forced;std::vector<std::array<uint64_t,3>> boundsArgs;
    ap::Hook* hook=nullptr;
    template<class T> void put(uint64_t at,T v){std::memcpy(&m[at-Base],&v,sizeof v);}
    template<class T> T get(uint64_t at){T v;std::memcpy(&v,&m[at-Base],sizeof v);return v;}
    Rec joint(uint64_t local,unsigned j){return get<Rec>(local+j*sizeof(Rec));}
    static bool read(void* c,uint64_t at,void* out,size_t n){
        auto* g=static_cast<Game*>(c);
        if(g->block.load()){g->entered=true;while(g->block.load())std::this_thread::yield();}
        if(g->deny||(g->failReadsAfter>=0&&int(g->reads++)>=g->failReadsAfter)||at<Base||at+n>Base+g->m.size())return false;
        std::memcpy(out,&g->m[at-Base],n);return true;}
    static bool write(void* c,uint64_t at,const void* in,size_t n){
        auto* g=static_cast<Game*>(c);
        if(g->deny||at<Base||at+n>Base+g->m.size())return false;
        std::memcpy(&g->m[at-Base],in,n);return true;}
    static void matricesFn(void* c,uint64_t pose){static_cast<Game*>(c)->matrices.push_back(pose);}
    static void boundsFn(void* c,uint64_t pose,uint64_t boxes,uint64_t aabb){auto* g=static_cast<Game*>(c);g->bounds.push_back(pose);g->boundsArgs.push_back({pose,boxes,aabb});}
    static void forcedFn(void* c,uint64_t model){auto* g=static_cast<Game*>(c);g->forced.push_back(model);if(g->hook)g->hook->afterAnimate(model);}   // the game's forced update animates the model too
    ap::Env env(){ap::Env e;e.ctx=this;e.read=read;e.write=write;e.matrices=matricesFn;e.bounds=boundsFn;e.forced=forcedFn;e.vtable=Vt;return e;}
    // A model: vtable, entity, pose index 0, pose 0's header over `joints` joints at its own local/matrix arrays, bind-like joints.
    uint64_t model(unsigned which,uint64_t entity,unsigned joints=J,uint64_t skeleton=Skel){
        const uint64_t mod=Base+0x1000+which*0x400,local=Base+LocalAt+which*Stride,mat=Base+MatAt+which*Stride;
        put<uint64_t>(mod,Vt);put<uint64_t>(mod+0x48,entity);put<int32_t>(mod+0x250,0);put<int32_t>(mod+0x338,1);
        const uint64_t pose=mod+0x170;
        put<uint64_t>(pose+0x20,skeleton);put<int32_t>(pose+0x28,4);put<uint64_t>(pose+0x30,local);put<uint64_t>(pose+0x38,local+joints*0x30);
        put<uint64_t>(pose+0x40,mat);put<uint64_t>(pose+0x48,mat+joints*0x40);
        for(unsigned j=0;j<joints;++j){Rec r{{0,0,0,1},{0.f,0.f,0.1f*float(j),1.f},{1,1,1,1}};put<Rec>(local+j*sizeof(Rec),r);}
        return mod;}
    uint64_t local(unsigned which){return Base+LocalAt+which*Stride;}
    uint64_t pose(unsigned which){return Base+0x1000+which*0x400+0x170;}
};
skeleton::Pose pose(unsigned joints=J,float hipsZ=1.f){
    skeleton::Pose p;p.layout=1;p.joints=uint16_t(joints);p.hipsJoint=1;p.hips={0.f,0.1f,hipsZ};
    p.set.assign(joints,true);p.q.assign(joints,skeleton::Quat{0,0,0,1});
    for(unsigned j=1;j<joints;++j){const double h=0.1*j;p.q[j]={0.f,0.f,float(std::sin(h)),float(std::cos(h))};}   // turn about z by 0.2*j rad
    return p;}
bool publish(enemypose::Board& b,uint64_t entity,const skeleton::Pose& p,float weight=1.f){
    enemypose::Snapshot s;return skeleton::toSnapshot(p,entity,weight,s)&&b.publish(entity,s);}
ap::Registration reg(uint64_t entity,uint64_t model,unsigned joints=J,float ratio=1.f,uint64_t skeleton=Skel){
    ap::Registration r;r.entity=entity;r.model=model;r.skeleton=skeleton;r.joints=uint16_t(joints);r.rig=ap::identityRig(joints);r.fit.ok=true;r.fit.ratio=ratio;return r;}
bool near(float a,float b,float e=1e-4f){return std::fabs(a-b)<=e;}
bool qIs(const Rec& r,const skeleton::Quat& q){   // the same rotation (either sign)
    const float d=r.q[0]*q[0]+r.q[1]*q[1]+r.q[2]*q[2]+r.q[3]*q[3];return near(std::fabs(d),1.f,1e-5f);}

void writesOnlyRegistered(){
    Game g;enemypose::Board board;ap::Hook h(8,g.env(),board);g.hook=&h;
    const uint64_t a=g.model(0,0x5000),b=g.model(1,0x5100);
    const auto p=pose();publish(board,0x5000,p);publish(board,0x5100,p);
    CHECK(h.add(reg(0x5000,a)));
    h.afterAnimate(b);   // not registered: nothing
    const uint64_t twin=g.model(2,0x5000);h.afterAnimate(twin);   // another model of the same entity (its old one was freed): not the registered one
    CHECK(g.matrices.empty()&&qIs(g.joint(g.local(2),5),{0,0,0,1}));
    CHECK(g.matrices.empty()&&qIs(g.joint(g.local(1),5),{0,0,0,1})&&h.counters().writes==0);
    h.afterAnimate(a);
    CHECK(h.counters().writes==1&&g.matrices.size()==1&&g.matrices[0]==g.pose(0));
    CHECK(qIs(g.joint(g.local(0),5),p.q[5])&&qIs(g.joint(g.local(0),40),p.q[40]));
    CHECK(qIs(g.joint(g.local(0),0),{0,0,0,1}));   // the root is the game's
    const Rec hips=g.joint(g.local(0),1);CHECK(near(hips.t[0],0)&&near(hips.t[1],0.1f)&&near(hips.t[2],1.f));
    CHECK(near(g.joint(g.local(0),9).t[2],0.9f));   // another joint's translation is the game's own
    CHECK(g.bounds.size()==1&&g.boundsArgs[0][0]==g.pose(0)&&g.boundsArgs[0][1]==a+0x308&&g.boundsArgs[0][2]==a+0x2e0);
    g.put<int32_t>(a+0x338,0);h.afterAnimate(a);
    CHECK(g.matrices.size()==2&&g.bounds.size()==1);   // bounds only when the model has them on
    CHECK(h.counters().gameUpdates==2);
    {uint64_t w=9,r=9;CHECK(h.bodyCounters(a,w,r)&&w==2&&r==0&&!h.bodyCounters(a+8,w,r));}   // this body's own count: two poses, none refused
    // a body that is not registered any more is left alone
    CHECK(h.remove(a));g.matrices.clear();h.afterAnimate(a);CHECK(g.matrices.empty()&&!h.has(a)&&h.used()==0);
    // pose index 1 is the pose being made: the second pose record
    CHECK(h.add(reg(0x5000,a)));g.put<int32_t>(a+0x250,1);
    const uint64_t pose1=a+0x170+0x70;g.put<uint64_t>(pose1+0x20,Skel);g.put<int32_t>(pose1+0x28,4);g.put<uint64_t>(pose1+0x30,g.local(0));g.put<uint64_t>(pose1+0x38,g.local(0)+J*0x30);
    g.put<uint64_t>(pose1+0x40,Base+MatAt);g.put<uint64_t>(pose1+0x48,Base+MatAt+J*0x40);
    g.matrices.clear();h.afterAnimate(a);CHECK(g.matrices.size()==1&&g.matrices[0]==pose1);
}

void refusesWhatDoesNotMatch(){
    Game g;enemypose::Board board;ap::Hook h(8,g.env(),board);
    const uint64_t a=g.model(0,0x5000);publish(board,0x5000,pose());CHECK(h.add(reg(0x5000,a)));
    auto untouched=[&]{return qIs(g.joint(g.local(0),5),{0,0,0,1})&&g.matrices.empty();};
    g.put<uint64_t>(a,Vt+0x40);h.afterAnimate(a);CHECK(untouched()&&h.counters().refusedCheck==1);g.put<uint64_t>(a,Vt);   // freed, another class there
    g.put<uint64_t>(a+0x48,0x5ff0);h.afterAnimate(a);CHECK(untouched()&&h.counters().refusedCheck==2);g.put<uint64_t>(a+0x48,0x5000);   // another entity
    g.put<int32_t>(a+0x170+0x28,3);h.afterAnimate(a);CHECK(untouched()&&h.counters().refusedCheck==3);g.put<int32_t>(a+0x170+0x28,4);   // not state 4
    g.put<uint64_t>(a+0x170+0x20,Skel+8);h.afterAnimate(a);CHECK(untouched()&&h.counters().refusedCheck==4);g.put<uint64_t>(a+0x170+0x20,Skel);   // another skeleton
    g.put<uint64_t>(a+0x170+0x38,g.local(0)+(J-1)*0x30);h.afterAnimate(a);CHECK(untouched()&&h.counters().refusedCheck==5);g.put<uint64_t>(a+0x170+0x38,g.local(0)+J*0x30);   // fewer joints
    g.put<uint64_t>(a+0x170+0x48,Base+MatAt+(J+1)*0x40);h.afterAnimate(a);CHECK(untouched()&&h.counters().refusedCheck==6);g.put<uint64_t>(a+0x170+0x48,Base+MatAt+J*0x40);   // another matrix count
    g.put<int32_t>(a+0x250,2);h.afterAnimate(a);CHECK(untouched()&&h.counters().refusedCheck==7);g.put<int32_t>(a+0x250,0);   // no such pose
    CHECK(h.counters().writes==0);
    // a pose of another layout on the board
    publish(board,0x5000,pose(J-1));h.afterAnimate(a);CHECK(untouched()&&h.counters().refusedCheck==8);
    publish(board,0x5000,pose());h.afterAnimate(a);CHECK(h.counters().writes==1);   // all of it fits again
}

void skipsATornOrUnreadablePose(){
    Game g;enemypose::Board board;ap::Hook h(8,g.env(),board);
    const uint64_t a=g.model(0,0x5000);CHECK(h.add(reg(0x5000,a)));
    h.afterAnimate(a);CHECK(h.counters().writes==0&&h.counters().refusedPose==1&&g.matrices.empty());   // nothing on the board
    publish(board,0x5000,pose());
    g.deny=true;h.afterAnimate(a);g.deny=false;CHECK(h.counters().unreadable==1&&h.counters().writes==0&&qIs(g.joint(g.local(0),5),{0,0,0,1}));
    for(int after=2;after<5;++after){   // a read that fails part-way (the header, the joints): nothing written, nothing called
        g.reads=0;g.failReadsAfter=after;h.afterAnimate(a);g.failReadsAfter=-1;}
    CHECK(h.counters().writes==0&&g.matrices.empty()&&qIs(g.joint(g.local(0),5),{0,0,0,1}));
    g.put<float>(g.local(0)+5*sizeof(Rec),5.f);   // the game's own joint is not a rotation: skipped whole
    h.afterAnimate(a);CHECK(h.counters().writes==0&&g.matrices.empty()&&qIs(g.joint(g.local(0),9),{0,0,0,1}));
    g.put<float>(g.local(0)+5*sizeof(Rec),0.f);h.afterAnimate(a);CHECK(h.counters().writes==1);
    // a write the game refuses: no matrices
    Game w;enemypose::Board wb;ap::Hook wh(8,w.env(),wb);const uint64_t m=w.model(0,0x5000);publish(wb,0x5000,pose());CHECK(wh.add(reg(0x5000,m)));
    w.deny=true;wh.afterAnimate(m);CHECK(w.matrices.empty()&&wh.counters().writes==0);
}

void appliesTheFit(){
    Game g;enemypose::Board board;ap::Hook h(8,g.env(),board);
    const uint64_t a=g.model(0,0x5000);publish(board,0x5000,pose(J,1.f));
    CHECK(h.add(reg(0x5000,a,J,0.8f)));
    h.afterAnimate(a);
    CHECK(near(g.joint(g.local(0),1).t[2],0.8f)&&near(g.joint(g.local(0),1).t[1],0.08f));   // the hips times the ratio
    // a half weight: the way between the body's own pose and the pose
    Game f;enemypose::Board fb;ap::Hook fh(8,f.env(),fb);const uint64_t m=f.model(0,0x5000);publish(fb,0x5000,pose(),0.5f);CHECK(fh.add(reg(0x5000,m)));
    fh.afterAnimate(m);
    const Rec j=f.joint(f.local(0),10);   // joint 10 turns by 2.0 rad; half the way is 1.0 rad
    const float angle=2.f*std::atan2(j.q[2],j.q[3]);CHECK(near(angle,1.0f,2e-2f));
    CHECK(near(f.joint(f.local(0),1).t[2],0.1f*0.5f+1.f*0.5f,1e-4f));
    // the short way round: the pose's rotation is the negative of the body's own
    Game s;enemypose::Board sb;ap::Hook sh(8,s.env(),sb);const uint64_t sm=s.model(0,0x5000);
    auto p=pose();for(auto& q:p.q)for(float& c:q)c=-c;publish(sb,0x5000,p,1.f);CHECK(sh.add(reg(0x5000,sm)));
    // joint 1 of the pose is rotated by 0.2 rad, stored negated: the body shows the rotation, not a half turn
    s.put<Rec>(s.local(0)+sizeof(Rec),Rec{{0,0,float(std::sin(0.1)),float(std::cos(0.1))},{0,0,0.f,1.f},{1,1,1,1}});
    sh.afterAnimate(sm);const Rec r=s.joint(s.local(0),1);CHECK(r.q[3]>0&&near(r.q[2],float(std::sin(0.1)),1e-4f));
}

void rigAndLatch(){
    // a body with its joints in the reverse order: the pose's joint j drives the body's joint J-1-j (joint 0 stays the root)
    Game g;enemypose::Board board;ap::Hook h(8,g.env(),board);
    const uint64_t a=g.model(0,0x5000);const auto p=pose();publish(board,0x5000,p);
    auto r=reg(0x5000,a);for(unsigned j=1;j<J;++j)r.rig.map[j]=int(J-j);
    r.rig.map[0]=0;
    charfit::Frame latch(J);for(unsigned j=0;j<J;++j){latch[j].t={0.5f,0.25f,0.125f*float(j)};latch[j].s={1.5f,1.5f,1.5f};}
    r.latch=&latch;r.fit.ratio=1.25f;
    CHECK(h.add(r));h.afterAnimate(a);
    CHECK(qIs(g.joint(g.local(0),J-5),p.q[5])&&qIs(g.joint(g.local(0),5),p.q[J-5]));
    const Rec x=g.joint(g.local(0),20);CHECK(near(x.t[0],0.5f)&&near(x.t[2],2.5f)&&near(x.s[0],1.5f));   // the body's own bind translations and scales
    const Rec root=g.joint(g.local(0),0);CHECK(near(root.t[2],0.f)&&near(root.s[0],1.f));                  // the root is left alone
    CHECK(near(g.joint(g.local(0),J-1).t[2],1.25f)&&near(g.joint(g.local(0),J-1).t[1],0.125f));            // the hips (pose joint 1 -> body joint J-1), scaled
    // a wide body (Deadman): its two upper arms get the pose's rotation turned out about their own z, nothing else changes
    {Game w;enemypose::Board wb;ap::Hook wh(8,w.env(),wb);const uint64_t m=w.model(0,0x5000);publish(wb,0x5000,p);
     auto wr=reg(0x5000,m);wr.rig.arms={7,36};wr.fit.armSpreadDeg=14.f;CHECK(wh.add(wr));wh.afterAnimate(m);
     CHECK(qIs(w.joint(w.local(0),7),charfit::spreadArm(p.q[7],14.f))&&qIs(w.joint(w.local(0),36),charfit::spreadArm(p.q[36],14.f)));
     CHECK(!qIs(w.joint(w.local(0),7),p.q[7])&&qIs(w.joint(w.local(0),8),p.q[8])&&qIs(w.joint(w.local(0),35),p.q[35]));}
    // refused registrations
    ap::Registration bad=reg(0x5000,a);bad.rig.map.resize(J-1);CHECK(!h.add(bad));
    bad=reg(0,a);CHECK(!h.add(bad));bad=reg(0x5000,a,J,0.f);CHECK(!h.add(bad));
    charfit::Frame shortFrame(J-1);bad=reg(0x5000,a);bad.latch=&shortFrame;CHECK(!h.add(bad));
}

void tableSize(){
    Game g;enemypose::Board board;ap::Hook h(2,g.env(),board);
    const uint64_t a=g.model(0,0x5000),b=g.model(1,0x5100),c=g.model(2,0x5200);
    CHECK(h.add(reg(0x5000,a))&&h.add(reg(0x5100,b)));
    CHECK(!h.add(reg(0x5200,c))&&h.counters().overflow==1&&h.used()==2);   // the third keeps its controls and is counted
    publish(board,0x5200,pose());h.afterAnimate(c);CHECK(g.matrices.empty());
    CHECK(h.remove(a)&&h.add(reg(0x5200,c)));publish(board,0x5200,pose());h.afterAnimate(c);CHECK(g.matrices.size()==1);   // a freed slot is used again
    CHECK(h.add(reg(0x5100,b)));CHECK(h.used()==2);   // the same body again replaces its registration
    ap::Hook big(100000,g.env(),board);CHECK(big.slots()==ap::SlotsMax);
}

void removeWaitsForTheDetour(){
    Game g;enemypose::Board board;ap::Hook h(8,g.env(),board);
    const uint64_t a=g.model(0,0x5000);publish(board,0x5000,pose());CHECK(h.add(reg(0x5000,a)));
    g.block=true;
    std::thread t([&]{h.afterAnimate(a);});
    while(!g.entered)std::this_thread::yield();
    const bool drained=h.remove(a,20);   // a detour is inside: the entity may not go
    CHECK(!drained);CHECK(h.counters().drainTimeouts==1);
    g.block=false;t.join();
    CHECK(h.remove(a));CHECK(!h.has(a));
    // the slot of a body that could not be drained is not given to another one while the detour is inside
    Game k;enemypose::Board kb;ap::Hook kh(1,k.env(),kb);const uint64_t m1=k.model(0,0x5000),m2=k.model(1,0x5100);publish(kb,0x5000,pose());publish(kb,0x5100,pose());
    CHECK(kh.add(reg(0x5000,m1)));k.block=true;std::thread u([&]{kh.afterAnimate(m1);});while(!k.entered)std::this_thread::yield();
    CHECK(!kh.remove(m1,10));CHECK(!kh.add(reg(0x5100,m2)));
    k.block=false;u.join();CHECK(kh.add(reg(0x5100,m2)));
}

void forcedUpdates(){
    Game g;enemypose::Board board;ap::Hook h(8,g.env(),board);g.hook=&h;
    const uint64_t a=g.model(0,0x5000);publish(board,0x5000,pose());CHECK(h.add(reg(0x5000,a)));
    CHECK(h.tick(1000,true,100)==0);          // the first look only starts the clock
    CHECK(h.tick(1050,true,100)==0&&g.forced.empty());   // 50 ms: not stale
    CHECK(h.tick(1100,true,100)==1&&g.forced.size()==1&&g.forced[0]==a&&h.counters().forced==1);
    CHECK(g.matrices.size()==1);              // the forced update animated the model (the fake animate is the detour)
    CHECK(h.counters().gameUpdates==0);       // and it was not the game's own update
    CHECK(h.tick(1116,true,100)==1);          // still stale: again
    h.afterAnimate(a);CHECK(h.counters().gameUpdates==1);   // the game animated it
    CHECK(h.tick(1130,true,100)==0&&h.tick(1200,true,100)==0);   // fresh at 1130, 70 ms before 1200
    CHECK(h.tick(1235,true,100)==1);          // stale again
    const size_t before=g.forced.size();
    CHECK(h.tick(1300,false,100)==0&&h.tick(1500,false,100)==0&&g.forced.size()==before);   // asleep (a load, a cutscene): never
    CHECK(h.tick(1516,true,100)==1);          // awake again, still stale
    g.put<uint64_t>(a,Vt+8);CHECK(h.tick(1600,true,100)==0&&g.forced.size()==before+1);     // not the model that was registered: not called
    // forcing does not count as the game's update and a model never registered is never forced
    Game n;enemypose::Board nb;ap::Hook nh(8,n.env(),nb);n.model(0,0x5000);CHECK(nh.tick(2000,true,100)==0&&nh.tick(2500,true,100)==0&&n.forced.empty());
}

// The install over fake code: the pinned bytes (read from this build's ds.exe), the entry jumped to the detour and the
// original prologue behind a jump in the trampoline; a changed byte anywhere refuses it and patches nothing.
const uint64_t ExeBase=0x140000000ull;
struct Exe {
    std::map<uint64_t,uint8_t> bytes;
    void put(uint64_t rva,std::initializer_list<uint8_t> b){uint64_t at=ExeBase+rva;for(uint8_t x:b)bytes[at++]=x;}
    Exe(){
        put(ap::Animate,{0x40,0x55,0x48,0x81,0xec,0xf0,0x00,0x00,0x00,0x48,0x8d,0x6c,0x24,0x20,0x48,0x89,0x9d,0xe8,0x00,0x00,0x00,0x48,0x89,0xb5,0xf0,0x00,0x00,0x00,0x48,0x89,0xbd,0xf8});
        put(ap::AnimateTail,{0x48,0x8b,0xcf,0xe8,0xde,0x01,0x9e,0xff,0x83,0xbb,0x38,0x03,0x00,0x00,0x00,0x74,0x16,0x4c,0x8d,0x83,0xe0,0x02,0x00,0x00,0x48,0x8b,0xcf,0x48,0x8d,0x93,0x08,0x03,0x00,0x00,0xe8,0xff,0xfd,0x9d,0xff});
        put(ap::ModelMatrices,{0x4c,0x8b,0xdc,0x57,0x41,0x57,0x48,0x81,0xec,0x58,0x01,0x00,0x00,0x48,0x8b,0x05,0xfc,0x65,0x1d,0x03});
        put(ap::Bounds,{0x40,0x53,0x48,0x81,0xec,0x90,0x00,0x00,0x00,0x48,0x8b,0x05,0xc0,0x69,0x1d,0x03});
        put(ap::ForcedUpdate,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0xc5,0xf8,0x29,0x74,0x24,0x20,0x48,0x8b,0xf9,0xe8,0xa8,0xc6,0x00,0x00});
        put(ap::PoseGetter,{0x48,0x63,0x81,0x50,0x02,0x00,0x00,0x48,0x6b,0xd0,0x70,0x48,0x8d,0x81,0x70,0x01,0x00,0x00,0x48,0x03,0xc2,0xc3});
        for(unsigned i=0;i<0x80;++i)bytes[ExeBase+ap::SkinnedModelVtable+i]=0;
        auto q=[&](uint64_t at,uint64_t v){for(int i=0;i<8;++i)bytes[ExeBase+at+uint64_t(i)]=uint8_t(v>>(8*i));};
        q(ap::SkinnedModelVtable,ExeBase+ap::SkinnedModelSlot0);q(ap::SkinnedModelVtable+ap::PoseGetterSlot,ExeBase+ap::PoseGetter);
    }
    discovery::Sampler sampler(){
        discovery::Sampler s([this](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=bytes.find(a+i);if(it==bytes.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},ExeBase);
        s.sections.push_back({ExeBase+0x1000,0x4000000,true});return s;}
    std::vector<uint8_t> get(uint64_t rva,size_t n){std::vector<uint8_t> v;for(size_t i=0;i<n;++i)v.push_back(bytes.at(ExeBase+rva+i));return v;}
};
void installAndPins(){
    constexpr uint64_t Detour=0x7ff612345678ull;
    {
        Exe exe;auto s=exe.sampler();CHECK(ap::verifyPins(s).empty());
        codepatch::MapMemory mem(exe.bytes);hotload::PatchTable table;codepatch::Group group("animpose",mem,table);codepatch::Arena arena(mem,ExeBase+0x5000000);
        const auto original=exe.get(ap::Animate,ap::EntryBytes);uint8_t* tramp=nullptr;
        const auto why=ap::plan(s,mem,arena,group,Detour,tramp);CHECK(why.empty());
        const auto entry=exe.get(ap::Animate,ap::EntryBytes);
        CHECK(entry[0]==0x48&&entry[1]==0xb8&&entry[10]==0xff&&entry[11]==0xe0);   // mov rax,detour; jmp rax
        uint64_t to=0;std::memcpy(&to,&entry[2],8);CHECK(to==Detour&&entry[12]==0x90&&entry[13]==0x90);
        CHECK(tramp&&std::memcmp(tramp,original.data(),original.size())==0&&tramp[14]==0xff&&tramp[15]==0x25);   // the prologue, then jmp [rip]
        uint64_t back=0;std::memcpy(&back,tramp+14+6,8);CHECK(back==ExeBase+ap::Animate+ap::EntryBytes);
        CHECK(group.restore()&&exe.get(ap::Animate,ap::EntryBytes)==original);
        CHECK(exe.get(ap::Animate+14,10)==std::vector<uint8_t>({0x48,0x89,0x9d,0xe8,0x00,0x00,0x00,0x48,0x89,0xb5}));   // the rest of the function is not touched
    }
    // every pinned site refused when it differs, with nothing patched
    struct Case {const char* what;uint64_t rva;};
    const Case cases[]={{"animate prologue",ap::Animate+3},{"animate prologue (after the 14 bytes)",ap::Animate+20},{"tail",ap::AnimateTail+9},{"tail call 2 opcode",ap::AnimateTail+0x22},
        {"tail call 1 target",ap::AnimateTail+4},{"tail call 2 target",ap::AnimateTail+0x23},{"matrices",ap::ModelMatrices+4},{"bounds",ap::Bounds+3},{"forced",ap::ForcedUpdate+5},{"getter",ap::PoseGetter+7},
        {"vtable slot 0",ap::SkinnedModelVtable},{"vtable getter slot",ap::SkinnedModelVtable+ap::PoseGetterSlot}};
    for(const auto& c:cases){
        Exe exe;exe.bytes[ExeBase+c.rva]^=0x01;auto s=exe.sampler();
        CHECK(!ap::verifyPins(s).empty());
        codepatch::MapMemory mem(exe.bytes);hotload::PatchTable table;codepatch::Group group("animpose",mem,table);codepatch::Arena arena(mem,ExeBase+0x5000000);
        const auto before=exe.get(ap::Animate,32);uint8_t* tramp=nullptr;
        CHECK(!ap::plan(s,mem,arena,group,Detour,tramp).empty());
        CHECK(exe.get(ap::Animate,32)==before&&!group.live());
        (void)c.what;
    }
    {   // a section that is not code, and an unreadable image
        Exe exe;auto s=exe.sampler();s.sections[0].executable=false;CHECK(!ap::verifyPins(s).empty());
        Exe gone;gone.bytes.erase(ExeBase+ap::Bounds);auto g=gone.sampler();CHECK(!ap::verifyPins(g).empty());
    }
}
// The Xbox app's compile (docs/design/xbox.md) through a map named "xbox": its own bytes at the mapped places (read from
// that build), the tail at its own `mov rcx,rdi` with the calls 7 and 0x26 bytes in; the install copies its 16-byte
// prologue (five pushes and sub rsp) to the trampoline, not the pinned 14, and jumps back after them.
void xboxInstall(){
    constexpr uint64_t Detour=0x7ff612345678ull;
    constexpr uint64_t XAnimate=0x24117a0,XTail=0x2411cfb,XMatrices=0x1e19a80,XBounds=0x1e196c0,XForced=0x2411510,XGetter=0x2320060,
        XVtable=0x441ff48,XSlot0=0x240cce0;
    static const image::Run runs[]={{ap::Bounds,XBounds,0x10},{ap::ModelMatrices,XMatrices,0x10},{ap::ForcedUpdate,XForced,0x20},
        {ap::PoseGetter,XGetter,0x18},{ap::SkinnedModelSlot0,XSlot0,1},{ap::Animate,XAnimate,0x20},{ap::AnimateTail,XTail,3},
        {ap::AnimateTail+3,XTail+7,5},{ap::AnimateTail+ap::AnimateTailBoundsCall,XTail+0x26,5},{ap::SkinnedModelVtable,XVtable,0x78}};
    static const image::Map xbox{"xbox","00",runs,sizeof runs/sizeof runs[0]};
    static const image::Map other{"other","00",runs,sizeof runs/sizeof runs[0]};
    struct XExe {
        std::map<uint64_t,uint8_t> bytes;
        void put(uint64_t rva,std::initializer_list<uint8_t> b){uint64_t at=ExeBase+rva;for(uint8_t x:b)bytes[at++]=x;}
        void rel(uint64_t call,uint64_t to){const int32_t r=int32_t(int64_t(to)-int64_t(call+5));for(int i=0;i<4;++i)bytes[ExeBase+call+1+uint64_t(i)]=uint8_t(r>>(8*i));}
        XExe(){
            put(XAnimate,{0x40,0x55,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0xd0,0x01,0x00,0x00,0x48,0x8d,0x6c,0x24,0x40,0x48,0x89,0x9d,0xc8,0x01,0x00,0x00,0x48,0x89,0xb5,0xd0});
            put(XTail,{0x48,0x8b,0xcf,0x44,0x89,0x65,0x30,0xe8,0,0,0,0,0x44,0x39,0xa3,0x38,0x03,0x00,0x00,0x74,0x16,0x4c,0x8d,0x83,0xe0,0x02,0x00,0x00,
                0x48,0x8b,0xcf,0x48,0x8d,0x93,0x08,0x03,0x00,0x00,0xe8,0,0,0,0});
            rel(XTail+7,XMatrices);rel(XTail+0x26,XBounds);
            put(XMatrices,{0x4c,0x8b,0xdc,0x53,0x56,0x48,0x81,0xec,0xb8,0x00,0x00,0x00,0x48,0x8b,0x05,0x6d});
            put(XBounds,{0x40,0x53,0x48,0x83,0xec,0x70,0x48,0x8b,0x41,0x20,0x4d,0x8b,0xd8,0x4c,0x8b,0xd2});
            put(XForced,{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe8,0xfe,0xfb,0xff,0xff,0x48,0x8d,0x9f,0xa8,0x03,0x00,0x00});
            put(XGetter,{0x48,0x63,0x81,0x50,0x02,0x00,0x00,0x48,0x6b,0xc0,0x70,0x48,0x05,0x70,0x01,0x00,0x00,0x48,0x03,0xc1,0xc3});
            for(unsigned i=0;i<0x78;++i)bytes[ExeBase+XVtable+i]=0;
            auto q=[&](uint64_t at,uint64_t v){for(int i=0;i<8;++i)bytes[ExeBase+at+uint64_t(i)]=uint8_t(v>>(8*i));};
            q(XVtable,ExeBase+XSlot0);q(XVtable+ap::PoseGetterSlot,ExeBase+XGetter);
        }
        discovery::Sampler sampler(const image::Map& m){
            discovery::Sampler s([this](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=bytes.find(a+i);if(it==bytes.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},image::Base(ExeBase,&m));
            s.sections.push_back({ExeBase+0x1000,0x5000000,true});return s;}
        std::vector<uint8_t> get(uint64_t rva,size_t n){std::vector<uint8_t> v;for(size_t i=0;i<n;++i)v.push_back(bytes.at(ExeBase+rva+i));return v;}
    };
    {
        XExe exe;auto s=exe.sampler(xbox);CHECK(ap::verifyPins(s).empty());CHECK(ap::entryBytes(s)==16);
        codepatch::MapMemory mem(exe.bytes);hotload::PatchTable table;codepatch::Group group("animpose",mem,table);codepatch::Arena arena(mem,ExeBase+0x6000000);
        const auto original=exe.get(XAnimate,16);uint8_t* tramp=nullptr;
        CHECK(ap::plan(s,mem,arena,group,Detour,tramp).empty());
        const auto entry=exe.get(XAnimate,16);
        uint64_t to=0;std::memcpy(&to,&entry[2],8);
        CHECK(entry[0]==0x48&&entry[1]==0xb8&&to==Detour&&entry[10]==0xff&&entry[11]==0xe0&&entry[12]==0x90&&entry[15]==0x90);
        CHECK(tramp&&std::memcmp(tramp,original.data(),16)==0&&tramp[16]==0xff&&tramp[17]==0x25);   // the whole 16-byte prologue, then jmp [rip]
        uint64_t back=0;std::memcpy(&back,tramp+16+6,8);CHECK(back==ExeBase+XAnimate+16);
        CHECK(exe.get(XAnimate+16,5)==std::vector<uint8_t>({0x48,0x8d,0x6c,0x24,0x40}));   // lea rbp,[rsp+0x40]: not touched
        CHECK(group.restore()&&exe.get(XAnimate,16)==original);
    }
    {   // the pinned bytes are not the Xbox build's: a map of another name refuses it; a changed Xbox byte or call too
        XExe exe;auto s=exe.sampler(other);CHECK(!ap::verifyPins(s).empty());CHECK(ap::entryBytes(s)==ap::EntryBytes);
        for(uint64_t at:{XAnimate+12,XTail+13,XTail+8,XTail+0x27,XMatrices+4,XBounds+5,XForced+9,XGetter+10,XVtable+ap::PoseGetterSlot}){
            XExe x;x.bytes[ExeBase+at]^=0x01;auto xs=x.sampler(xbox);CHECK(!ap::verifyPins(xs).empty());}
    }
}
}
// The four setters the mod calls: the same bytes in both builds, a different function there refused.
void setters(){
    namespace ap=mod::animpose;
    auto img=std::make_unique<mod::fakexbox::Image>();img->put(ap::setterPins());
    CHECK(ap::settersOk(img->sampler)&&ap::setterPins().size()==4);
    for(const auto& p:ap::setterPins()){
        const uint64_t at=img->build(p.rva);img->mem[at+1]^=1;
        CHECK(!ap::settersOk(img->sampler));img->mem[at+1]^=1;}
    CHECK(ap::settersOk(img->sampler));
}
// Drawn larger or smaller: only the root's scale, only of the body that has a size, with or without a pose of ours, and its own again.
void sizes(){
    Game g;enemypose::Board board;ap::Hook h(8,g.env(),board);g.hook=&h;const uint64_t a=g.model(0,0x5000),b=g.model(1,0x5100);
    CHECK(h.size(a,0x5000,6.f)&&h.sized()==1);h.afterAnimate(b);CHECK(g.matrices.empty()&&g.joint(g.local(1),0).s[0]==1);
    h.afterAnimate(a);CHECK(g.matrices.size()==1&&g.matrices[0]==g.pose(0)&&g.bounds.size()==1&&g.joint(g.local(0),0).s[0]==6&&g.joint(g.local(0),0).s[2]==6&&g.joint(g.local(0),1).s[0]==1&&g.joint(g.local(0),0).t[2]==0);
    CHECK(h.size(a,0x5000,.4f)&&h.sized()==1);h.afterAnimate(a);CHECK(near(g.joint(g.local(0),0).s[1],.4f));
    // A pose of ours as well: that first, then the size.
    const auto p=pose();publish(board,0x5000,p);CHECK(h.add(reg(0x5000,a)));g.matrices.clear();h.afterAnimate(a);CHECK(h.counters().writes==1&&qIs(g.joint(g.local(0),5),p.q[5])&&near(g.joint(g.local(0),0).s[1],.4f)&&g.matrices.size()==2);h.remove(a);
    // Its own again: nothing is written for it. What was freed is left alone.
    CHECK(h.size(a,0x5000,1.f)&&h.sized()==0);g.matrices.clear();h.afterAnimate(a);CHECK(g.matrices.empty());
    CHECK(h.size(b,0x5100,3.f));g.put<uint64_t>(b+0x48,0x7777);h.afterAnimate(b);CHECK(g.matrices.empty()&&g.joint(g.local(1),0).s[0]==1);
    CHECK(!h.size(a,0x5000,0.f)&&!h.size(a,0x5000,std::nanf(""))&&!h.size(0,1,2.f));
    for(uint64_t i=0;i<ap::Hook::SizedMax-1;++i)CHECK(h.size(0x900000+i,1,2.f));
    CHECK(!h.size(0xa00000,1,2.f)&&h.size(0x900000,1,1.f)&&h.size(0xa00000,1,2.f));
}
int main(){
    sizes();
    setters();
    writesOnlyRegistered();refusesWhatDoesNotMatch();skipsATornOrUnreadablePose();appliesTheFit();rigAndLatch();tableSize();
    removeWaitsForTheDetour();forcedUpdates();installAndPins();xboxInstall();
    if(failures){std::fprintf(stderr,"animpose: %u failures\n",failures);return 1;}
    std::puts("animpose test passed");return 0;
}
