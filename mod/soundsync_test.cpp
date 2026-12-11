// Sound and voice from other players' bodies, the game side's pure parts (soundsync.h) over a fake byte map: the hot ring, the RTTI getter
// decode, the pose's joints, the talk component and message, the owner chain, the sentence map, the capture of our Sam's posts and the
// receive plan. Each protection has a mutant (the Makefile's SOUNDSYNC list). No game, no thread: the hooks are Windows-only.
#include "soundsync.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "../common/test_support.h"
using namespace mod::soundsync;
using namespace mod::soundrules;
namespace {
constexpr uint64_t Base=0x10000,ImgEnd=0x6000000;
struct Mem:testsup::Memory{
    void bytes(uint64_t a,const void* p,size_t n){put_bytes(a,p,n);}
    // A type: a vtable whose slot 0 is `lea rax,[rip+X]; ret` to the descriptor, whose name is at +0x40.
    uint64_t type(uint64_t vt,uint64_t fn,uint64_t rtti,const char* name,uint64_t nameAt){
        put<uint64_t>(vt,fn);
        const uint8_t lea[8]={0x48,0x8D,0x05,0,0,0,0,0xC3};bytes(fn,lea,8);
        put<int32_t>(fn+3,int32_t(int64_t(rtti)-int64_t(fn+7)));
        put<uint64_t>(rtti+0x40,nameAt);bytes(nameAt,name,std::strlen(name)+1);return vt;}
    void obj(uint64_t o,uint64_t vt){put<uint64_t>(o,vt);}
};
const uint64_t Sent=Base+RvaRttiSentence,Group=Base+RvaRttiGroup;
void ring(){
    HotRing r;HotRec x;CHECK(!r.pop(x));
    for(uint32_t i=1;i<=3;++i){HotRec a;a.kind=Hot::post;a.a=i;a.b=i*2;a.obj=77+i;a.w3=5;a.w4=6;a.qpc=9;r.push(a);}
    CHECK(r.pop(x)&&x.kind==Hot::post&&x.a==1&&x.b==2&&x.obj==78&&x.w3==5&&x.w4==6&&x.qpc==9&&r.pop(x)&&x.a==2&&r.pop(x)&&x.a==3&&!r.pop(x)&&r.dropped()==0);
    HotRing l;for(uint32_t i=1;i<=HotRing::Cap+10;++i){HotRec a;a.a=i;l.push(a);}
    CHECK(l.pop(x)&&x.a==11&&l.dropped()==10);   // lapped: the oldest ten are gone and counted, the rest in order
    uint32_t n=1;while(l.pop(x))++n;CHECK(n==HotRing::Cap);
}
void rtti(){
    Mem m;m.type(0x30000,0x31000,Base+0x500,"DSTalkComponent",0x32000);m.obj(0x40000,0x30000);
    CHECK(rttiOf(m.reader(),Base,ImgEnd,0x40000)==Base+0x500&&rttiOf(m.reader(),Base,ImgEnd,0)==0);
    CHECK(rttiOf(m.reader(),Base,ImgEnd,0x40008)==0);                  // not an object
    std::string n;CHECK(rttiName(m.reader(),Base,ImgEnd,Base+0x500,n)&&n=="DSTalkComponent");
    CHECK(!rttiName(m.reader(),Base,ImgEnd,0x400,n)&&n.empty());     // not in the image
    m.put<uint8_t>(0x31000+7,0x90);                                  // the getter no longer ends in ret: not a getter
    CHECK(rttiOf(m.reader(),Base,ImgEnd,0x40000)==0);
    m.put<uint8_t>(0x31000+7,0xC3);m.obj(0x40010,0x9);               // a vtable outside the image
    CHECK(rttiOf(m.reader(),Base,ImgEnd,0x40010)==0);
}
// An entity with a root (position and a rotation), no model.
void entity(Mem& m,uint64_t e,double x,double y,double z){
    const double p[3]={x,y,z};m.bytes(e+EntRoot,p,24);const float rot[9]={1,0,0,0,1,0,0,0,1};m.bytes(e+EntRoot+24,rot,36);}
void joints(){
    Mem m;entity(m,0x50000,100,200,10);Joints j;
    CHECK(readJoints(m.reader(),Base,0x50000,j)&&j.ok&&j.fromModel==0&&j.root[0]==100);
    double fb[3];fallbackJoint(1,j.root,fb);CHECK(j.p[1][2]==fb[2]&&j.p[1][0]==100);
    CHECK(!readJoints(m.reader(),Base,0,j)&&!j.ok);
    { // a root that changes between two reads is refused
        int reads=0;Reader torn=[&](uint64_t a,void* o,size_t n){bool ok=m.read(a,o,n);if(ok&&a==0x50000+EntRoot&&n==0x3C&&++reads==2)static_cast<uint8_t*>(o)[0]^=1;return ok;};
        CHECK(!readJoints(torn,Base,0x50000,j));}
    // the model: a SkinnedModel with a pose of 77 joint matrices
    const uint64_t sm=0x60000,hdr=sm+SmPoses,mb=0x70000;m.put<uint64_t>(0x50000+EntModel,sm);m.put<uint64_t>(sm,Base+RvaSkinnedVtable);m.put<uint64_t>(sm+SmEntity,0x50000);
    for(uint64_t k=0;k<PoseSize;++k)m.put<uint8_t>(hdr+k,0);
    m.put<int32_t>(sm+SmPoseIdx,0);m.put<int32_t>(hdr+PoseState,int32_t(PoseStateModel));m.put<uint64_t>(hdr+PoseModel,mb);m.put<uint64_t>(hdr+PoseModelEnd,mb+JointCount*0x40);
    for(unsigned s=0;s<Slots;++s){const float t[4]={0.1f*float(s),0,0.5f+0.1f*float(s),1};m.bytes(mb+0x40ull*SlotJoint[s]+0x30,t,16);}
    CHECK(readJoints(m.reader(),Base,0x50000,j)&&j.fromModel==Slots&&std::fabs(j.p[2][0]-100.2)<1e-4&&std::fabs(j.p[2][2]-10.7)<1e-4&&std::fabs(j.p[6][2]-11.1)<1e-4);
    // a joint far from the body (a bad pose) falls back to the root's height, the rest stay
    const float away[4]={0,0,9,1};m.bytes(mb+0x40ull*SlotJoint[1]+0x30,away,16);
    CHECK(readJoints(m.reader(),Base,0x50000,j)&&j.fromModel==Slots-1&&j.p[1][2]==fb[2]);
    m.put<uint64_t>(sm+SmEntity,0x1);                                   // a model that belongs to another entity: root only
    CHECK(readJoints(m.reader(),Base,0x50000,j)&&j.ok&&j.fromModel==0);
}
void owner(){
    Mem m;
    m.type(0x30000,0x31000,Base+0x500,"DSCustomSoundComponent",0x32000);m.type(0x30100,0x31100,Base+0x600,"CameraEntity",0x32100);
    m.type(0x30200,0x31200,Base+0x700,"DSTalkComponent",0x32200);m.type(0x30300,0x31300,Base+0x800,"PlayerEntity",0x32300);
    m.type(0x30400,0x31400,Base+0x900,"DSCustomSoundComponentRep",0x32400);
    const uint64_t local=0x50000;m.obj(local,0x30300);
    const uint64_t comp=0x51000;m.obj(comp,0x30000);m.put<uint64_t>(comp+CompOwner,local);
    auto f=ownerFacts(m.reader(),Base,ImgEnd,comp,local);
    CHECK(f.depth==0&&f.customSound&&!f.talk&&!f.camera);
    // through the representation (its +0x20 is the component)
    const uint64_t rep=0x52000;m.obj(rep,0x30400);m.put<uint64_t>(rep+0x20,comp);std::string label;
    f=ownerFacts(m.reader(),Base,ImgEnd,rep,local,&label);CHECK(f.depth==0&&f.customSound&&label.find("DSCustomSoundComponent")==0);
    // a component of the camera entity under Sam: depth 1, camera
    const uint64_t cam=0x53000,cc=0x54000;m.obj(cam,0x30100);m.put<uint64_t>(cam+EntParent,local);m.obj(cc,0x30000);m.put<uint64_t>(cc+CompOwner,cam);
    f=ownerFacts(m.reader(),Base,ImgEnd,cc,local);CHECK(f.depth==1&&f.camera);
    // another player's component, and a talk component
    const uint64_t other=0x55000,oc=0x56000;m.obj(other,0x30300);m.obj(oc,0x30000);m.put<uint64_t>(oc+CompOwner,other);
    f=ownerFacts(m.reader(),Base,ImgEnd,oc,local,&label);CHECK(f.depth==-1&&label.find("not ours")!=std::string::npos);
    const uint64_t tc=0x57000;m.obj(tc,0x30200);m.put<uint64_t>(tc+CompOwner,local);f=ownerFacts(m.reader(),Base,ImgEnd,tc,local);CHECK(f.depth==0&&f.talk);
    CHECK(ownerFacts(m.reader(),Base,ImgEnd,0,local).depth==-1&&ownerFacts(m.reader(),Base,ImgEnd,comp,0).depth==-1);
}
void talk(){
    Mem m;m.type(0x30000,0x31000,Sent,"SentenceResource",0x32000);
    const uint64_t local=0x50000,comp=0x51000,msg=0x52000,arr=0x53000;
    m.put<uint64_t>(comp+CompOwner,local);m.put<int32_t>(msg+MsgCount,2);m.put<uint64_t>(msg+MsgEntries,arr);m.put<uint8_t>(msg+MsgStop,0);
    for(unsigned i=0;i<2;++i){const uint64_t s=0x60000+i*0x100;m.obj(s,0x30000);uint8_t g[16];for(int k=0;k<16;++k)g[k]=uint8_t(i*16+k+1);m.bytes(s+ObjectGuid,g,16);m.put<uint64_t>(arr+i*EntrySize,s);}
    Talk t=readTalk(m.reader(),Base,ImgEnd,comp,msg,local);
    CHECK(t.ok&&t.ours&&t.n==2&&t.guid[0][0]==1&&t.guid[1][0]==17&&t.guid[1][15]==32);
    CHECK(!readTalk(m.reader(),Base,ImgEnd,comp,msg,0x99999).ok);                 // another's talk
    m.put<uint8_t>(msg+MsgStop,1);CHECK(!readTalk(m.reader(),Base,ImgEnd,comp,msg,local).ok);   // a stop, not a start
    m.put<uint8_t>(msg+MsgStop,0);m.put<int32_t>(msg+MsgCount,0);CHECK(!readTalk(m.reader(),Base,ImgEnd,comp,msg,local).ok);
    m.put<int32_t>(msg+MsgCount,1);m.type(0x30100,0x31100,Base+0x500,"Other",0x32100);m.obj(0x60000,0x30100);   // an entry that is not a sentence
    CHECK(!readTalk(m.reader(),Base,ImgEnd,comp,msg,local).ok);
    m.put<int32_t>(msg+MsgCount,9);m.obj(0x60000,0x30000);t=readTalk(m.reader(),Base,ImgEnd,comp,msg,local);CHECK(t.n<=4);
    // the talk component on an entity
    entity(m,0x70000,0,0,0);m.put<int32_t>(0x70000+EntComponents,2);m.put<uint64_t>(0x70000+EntComponents+8,0x71000);m.put<uint64_t>(0x71000,0x72000);m.put<uint64_t>(0x71008,0x73000);
    m.put<uint64_t>(0x72000,0x1);m.put<uint64_t>(0x73000,Base+RvaTalkVtable);
    CHECK(talkOf(m.reader(),Base,0x70000)==0x73000&&talkOf(m.reader(),Base,0x50000)==0);
}
void sentences(){
    Mem m;m.type(0x30000,0x31000,Sent,"SentenceResource",0x32000);m.type(0x30100,0x31100,Group,"DSSituationSentenceGroupResource",0x32100);m.type(0x30200,0x31200,Base+0x500,"Other",0x32200);
    const uint64_t local=0x50000,group=0x51000;m.put<uint64_t>(local+VoiceManager+ManagerGroup,group);m.obj(group,0x30100);
    m.put<int32_t>(group+GroupSituations,1);m.put<uint64_t>(group+GroupSituations+8,0x52000);m.put<uint64_t>(0x52000,0x53000);
    m.put<int32_t>(0x53000+SituationSentences,2);m.put<uint64_t>(0x53000+SituationSentences+8,0x54000);m.put<uint64_t>(0x54000,0x55000);m.put<uint64_t>(0x54008,0x55100);
    m.put<uint64_t>(0x55000+PlayerSentenceRef,0x56000);m.put<uint64_t>(0x55100+PlayerSentenceRef,0x56100);
    m.obj(0x56000,0x30000);m.obj(0x56100,0x30200);uint8_t g[16]={9,8,7};m.bytes(0x56000+ObjectGuid,g,16);uint8_t g2[16]={1};m.bytes(0x56100+ObjectGuid,g2,16);
    SentenceMap s=sentencesOf(m.reader(),Base,ImgEnd,local);
    std::array<uint8_t,16> k{};std::memcpy(k.data(),g,16);
    CHECK(s.why.empty()&&s.sentences==1&&s.situations==1&&s.bad==1&&s.by.count(k)&&s.by[k]==0x56000);   // the entry that is not a sentence is counted, not mapped
    m.obj(group,0x30200);CHECK(!sentencesOf(m.reader(),Base,ImgEnd,local).why.empty());                    // not the sentence group
    CHECK(!sentencesOf(m.reader(),Base,ImgEnd,0x99000).why.empty());
}
// ---- capture
HotRec reg(uint64_t obj,uint64_t ctx){HotRec r;r.kind=Hot::reg;r.obj=obj;r.w3=ctx;return r;}
HotRec post(uint64_t obj,uint32_t ev,uint32_t pid,double x,double y,double z){
    HotRec r;r.kind=Hot::post;r.obj=obj;r.a=ev;r.b=pid;float f[3]={float(x),float(y),float(z)};uint32_t u[3];std::memcpy(u,f,12);r.w3=uint64_t(u[0])|uint64_t(u[1])<<32;r.w4=uint64_t(u[2])|(1ull<<32);r.qpc=0;return r;}
struct Cap{
    Mem m;Allow allow;Capture cap{allow};CaptureEnv env;std::vector<Item> out;
    Cap(){
        m.type(0x30000,0x31000,Base+0x500,"DSCustomSoundComponent",0x32000);m.type(0x30100,0x31100,Base+0x600,"PlayerEntity",0x32100);
        m.obj(0x50000,0x30100);m.obj(0x51000,0x30000);m.put<uint64_t>(0x51000+CompOwner,0x50000);                       // our Sam and his sound component
        m.obj(0x52000,0x30100);m.obj(0x53000,0x30000);m.put<uint64_t>(0x53000+CompOwner,0x52000);                       // another entity's component
        env.read=m.reader();env.base=Base;env.imageEnd=ImgEnd;env.local=0x50000;env.qpcPerMs=1;env.inPlay=true;env.nowMs=1000;
        entity(m,0x50000,100,200,10);readJoints(env.read,Base,0x50000,env.joints);}
    void feed(const HotRec& r){cap.feed(r,env,out);}
};
void capture(){
    const uint32_t ev=SeedEvents[0];
    { Cap c;                                  // a component of our Sam: sent, learned, the joint near the post chosen
      c.feed(reg(1,0x51000));c.feed(post(1,ev,5,100.1,200,9.9));
      CHECK(c.out.size()==1&&c.out[0].event==ev&&c.out[0].kind==Kind::event&&c.cap.stats().sent==1&&c.cap.stats().learned==(c.allow.known(ev)?1u:0u)&&c.out[0].slot<Slots);
      CHECK(c.cap.stats().sentSeeded==1&&c.cap.stats().sentUnseeded==0&&c.cap.stats().sentByCat[Foley]==1&&c.cap.stats().sentEvents.at(ev)==1);
      CHECK(c.cap.stats().sentBySlot[c.out[0].slot]==1);
      CHECK(c.out[0].ageMs==1000); }
    { Cap c;uint32_t novel=0x1234567;         // an event never seen before is learned from our own owned post
      c.feed(reg(1,0x51000));c.feed(post(1,novel,5,100,200,10));
      CHECK(c.allow.known(novel)&&c.out.size()==1&&c.cap.stats().learned==1&&c.cap.stats().sentSeeded==0&&c.cap.stats().sentUnseeded==1&&c.cap.stats().sentEvents.at(novel)==1); }
    { Cap c;                                  // another entity's object, and one never registered: nothing
      c.feed(reg(2,0x53000));c.feed(post(2,ev,5,100,200,10));c.feed(post(3,ev,5,100,200,10));
      CHECK(c.out.empty()&&c.cap.stats().unowned>=2); }
    { Cap c;c.feed(reg(1,0x51000));c.feed(post(1,DenyEvents[0],5,100,200,10));   // a denied event is never sent or learned
      CHECK(c.out.empty()&&c.cap.stats().denied==1&&!c.allow.known(DenyEvents[0])); }
    { Cap c;c.feed(reg(1,0x51000));c.feed(post(1,ev,0,100,200,10));             // the game's own post failed (no playing id)
      CHECK(c.out.empty()&&c.cap.stats().noPid==1); }
    { Cap c;c.env.inPlay=false;c.feed(reg(1,0x51000));c.feed(post(1,ev,5,100,200,10));   // a menu, a pause, a cutscene
      CHECK(c.out.empty()&&c.cap.stats().gated==1); }
    { Cap c;c.feed(reg(4,0));                                                  // an emitter: footsteps by position
      c.feed(post(4,SeedSteps1,5,100.2,200.1,10));CHECK(c.out.size()==1&&c.cap.stats().sentByCat[Steps]==1&&c.cap.stats().sentSeeded==1&&c.cap.stats().sentEvents.at(SeedSteps1)==1);
      c.feed(post(4,ev+1,5,160,200,10));CHECK(c.out.size()==1&&c.cap.stats().farOff==1);   // 60 m away: another body's step
      c.feed(post(4,ev+2,5,0,0,0)); CHECK(c.out.size()==1);   // a post with no position at all is far from the body: refused
    }
    { Cap c;c.feed(reg(1,0x51000));                                            // the same event at the same place twice in a moment is one sound
      c.feed(post(1,ev,5,100,200,10));c.feed(post(1,ev,6,100,200,10));CHECK(c.out.size()==1&&c.cap.stats().repeat==1); }
    { Cap c;c.feed(reg(1,0x51000));                                            // a flood: the bucket's burst, then nothing until it refills
      for(uint32_t i=0;i<20;++i)c.feed(post(1,0x100000+i,5,100,200,10));
      CHECK(c.out.size()==size_t(SendBurst)&&c.cap.stats().rate==20-size_t(SendBurst));
      c.env.nowMs+=1000;for(uint32_t i=0;i<3;++i)c.feed(post(1,0x200000+i,5,100,200,10));CHECK(c.out.size()==size_t(SendBurst)+3); }
    { Cap c;c.feed(reg(1,0x51000));                                            // RTPC values set on the object travel with its next post (the last four, newest kept)
      for(uint32_t i=1;i<=5;++i){HotRec r;r.kind=Hot::rtpc;r.obj=1;r.a=i;float v=float(i);std::memcpy(&r.b,&v,4);c.feed(r);}
      c.feed(post(1,ev,5,100,200,10));
      CHECK(c.out.size()==1&&c.out[0].nrtpc==MaxRtpc&&c.out[0].rtpc[0].id==2&&c.out[0].rtpc[3].id==5&&c.out[0].rtpc[3].value==5.0f); }
    { Cap c;c.feed(reg(1,0x51000));HotRec u;u.kind=Hot::unreg;u.obj=1;c.feed(u);   // an unregistered object is nobody's (its id may be reused)
      c.feed(post(1,ev,5,100,200,10));CHECK(c.out.empty()); }
    { Cap c;c.env.joints.ok=false;c.feed(reg(1,0x51000));c.feed(post(1,ev,5,100,200,10));CHECK(c.out.empty()&&c.cap.stats().noJoints==1); }
    { Cap c;Talk t;t.ok=true;t.n=4;for(unsigned i=0;i<4;++i)t.guid[i][0]=uint8_t(i+1);   // a talk: voice items under their own, smaller bucket
      c.cap.line(t,120,1000,c.out);CHECK(c.out.size()==size_t(SendVoiceBurst)&&c.out[0].kind==Kind::voice&&c.out[2].guid[0]==3&&c.out[0].ageMs==120&&c.cap.stats().voiceDropped==1); }
    { Cap c;HotRec r;r.kind=Hot::recapture;r.a=ev;c.feed(r);   // our own replay seen at the detour: provenance counted, never sent
      CHECK(c.out.empty()&&c.cap.stats().recaptured==1&&c.cap.stats().recapturedEvents.at(ev)==1&&c.cap.stats().sent==0
            &&c.cap.stats().sentEvents.empty()); }
}
// ---- receive
std::vector<uint8_t> payload(std::vector<Item> v){return encode(v.data(),v.size());}
Item footAt(uint32_t ev,uint8_t slot=2){Item it;it.kind=Kind::event;it.event=ev;it.slot=slot;it.cat=Steps;it.ageMs=10;it.offCm[0]=100;it.nrtpc=1;it.rtpc[0]={3,0.5f};return it;}
SourceView body(double m=5){SourceView v;v.haveBody=true;v.entity=0x5000;v.bodyM=m;v.haveTalker=true;for(unsigned s=0;s<Slots;++s){v.joints.p[s][0]=10;v.joints.p[s][1]=20;v.joints.p[s][2]=1+0.1*s;}return v;}
void receive(){
    const uint32_t ev=SeedEvents[0];
    { Allow a;Receive r(a);auto p=payload({footAt(SeedSteps1)});
      CHECK(r.take(7,p.data(),p.size(),1000)&&r.stats().queued==1&&r.stats().heardBySource.at(7)==1);
      Plan plan=r.plan(1005,false,true,true,[](uint64_t){return body();},nullptr);
      CHECK(plan.posts.size()==1&&plan.posts[0].source==7&&plan.posts[0].event==SeedSteps1&&plan.posts[0].slot==2&&plan.posts[0].fresh&&plan.posts[0].nrtpc==1&&plan.posts[0].rtpc[0].id==3);
      CHECK(r.stats().plannedSeeded==1&&r.stats().plannedUnseeded==0&&r.stats().plannedByCat[Steps]==1&&r.stats().plannedBySlot[2]==1&&r.stats().plannedEvents.at(SeedSteps1)==1&&r.stats().plannedBySource.at(7)==1);
      CHECK(std::fabs(plan.posts[0].at[0]-11.0)<1e-9&&std::fabs(plan.posts[0].at[2]-1.2)<1e-9);          // the joint plus the offset (1 m in x)
      // the same body's same joint keeps its object, the tracker follows what the game accepted and stops it in time
      auto p2=payload({footAt(SeedSteps1)});r.take(7,p2.data(),p2.size(),1100);
      Plan again=r.plan(1105,false,true,true,[](uint64_t){return body();},nullptr);CHECK(again.posts.size()==1&&!again.posts[0].fresh&&again.posts[0].pool==plan.posts[0].pool);
      Plan stops;r.posted(41,7,SeedSteps1,1005,stops);CHECK(stops.stops.empty()&&r.playing()==1&&r.stats().playedEventsBySource.at(7).at(SeedSteps1)==1);
      Plan later=r.plan(1005+StopAfterMs+1,false,true,true,[](uint64_t){return SourceView{};},nullptr);CHECK(later.stops.size()==1&&later.stops[0]==41&&r.playing()==0); }
    { Allow a;Receive r(a);auto bad=payload({footAt(ev)});bad[3]=9;                            // a payload that does not decode is refused whole
      CHECK(!r.take(7,bad.data(),bad.size(),1000)&&r.stats().bad==1&&r.stats().queued==0&&r.stats().heardBySource.empty()); }
    { Allow a;Receive r(a);auto p=payload({footAt(DenyEvents[0]),footAt(0x7777777)});r.take(7,p.data(),p.size(),1000);   // a denied event, and one the game never posted here
      Plan plan=r.plan(1001,false,true,true,[](uint64_t){return body();},nullptr);CHECK(plan.posts.empty()&&r.stats().plannedSeeded==0&&r.stats().plannedUnseeded==0&&r.stats().refused.size()==1&&r.stats().refused.begin()->second==2); }
    { Allow a;a.learn(0x7777777);Receive r(a);auto p=payload({footAt(0x7777777)});r.take(7,p.data(),p.size(),1000);   // learned from our own game: allowed
      CHECK(r.plan(1001,false,true,true,[](uint64_t){return body();},nullptr).posts.size()==1&&r.stats().plannedSeeded==0&&r.stats().plannedUnseeded==1); }
    { Allow a;Receive r(a);auto p=payload({footAt(ev)});r.take(7,p.data(),p.size(),1000);       // gated: a pause or cutscene stops what plays and plays nothing
      Plan s;r.posted(5,7,ev,1000,s);Plan plan=r.plan(1001,true,true,true,[](uint64_t){return body();},nullptr);
      CHECK(plan.posts.empty()&&plan.stops.size()==1&&plan.stops[0]==5&&r.playing()==0); }
    { Allow a;Receive r(a);auto p=payload({footAt(ev)});r.take(7,p.data(),p.size(),1000);       // no drawn body, a body far off, a late item: nothing
      CHECK(r.plan(1001,false,true,true,[](uint64_t){return SourceView{};},nullptr).posts.empty());
      r.take(7,p.data(),p.size(),2000);CHECK(r.plan(2001,false,true,true,[](uint64_t){return body(MaxM+1);},nullptr).posts.empty());
      r.take(7,p.data(),p.size(),3000);CHECK(r.plan(3000+MaxLateMs+50,false,true,true,[](uint64_t){return body();},nullptr).posts.empty()); }
    { Allow a;Receive r(a);std::vector<Item> many(16,footAt(ev));for(unsigned i=0;i<16;++i)many[i].event=SeedEvents[i];   // a source over its rate: the burst only
      for(int k=0;k<4;++k){auto p=payload(many);r.take(7,p.data(),p.size(),1000);}
      CHECK(r.stats().rate>0&&r.stats().items==64&&r.stats().queued<64); }
    { Allow a;Receive r(a);auto p=payload({footAt(ev)});r.take(7,p.data(),p.size(),1000);        // a player who leaves: his queue, his sounds, his pool objects
      Plan pl=r.plan(1001,false,true,true,[](uint64_t){return body();},nullptr);uint64_t bs=0;uint8_t bl=0;CHECK(pl.posts.size()==1&&r.pool().bound(pl.posts[0].pool,bs,bl)&&bs==7);
      r.take(7,p.data(),p.size(),1002);
      Plan s;r.posted(9,7,ev,1000,s);Plan g;r.gone(7,g);CHECK(g.stops.size()==1&&g.stops[0]==9&&r.playing()==0&&!r.pool().bound(pl.posts[0].pool,bs,bl));
      CHECK(r.plan(1011,false,true,true,[](uint64_t){return body();},nullptr).posts.empty()); }
    { Allow a;Receive r(a);Item v;v.kind=Kind::voice;v.ageMs=5;v.guid[0]=4;auto p=payload({v});            // a voice line: needs our sentence, a talker and a body
      SentenceMap sm;std::array<uint8_t,16> g{};g[0]=4;sm.by[g]=0x9999;
      r.take(7,p.data(),p.size(),1000);Plan plan=r.plan(1001,false,true,true,[](uint64_t){return body();},&sm);
      CHECK(plan.voices.size()==1&&plan.voices[0].sentence==0x9999&&plan.voices[0].entity==0x5000);
      r.take(7,p.data(),p.size(),1100);CHECK(r.plan(1101,false,true,true,[](uint64_t){return body();},&sm).voices.empty()&&r.stats().dupes==1);   // the same line twice at once is one
      r.take(7,p.data(),p.size(),5000);CHECK(r.plan(5001,false,true,true,[](uint64_t){return body();},nullptr).voices.empty());       // a sentence we do not have
      r.take(7,p.data(),p.size(),6000);CHECK(r.plan(6001,false,true,false,[](uint64_t){return body();},&sm).voices.empty()); }          // voice switched off
}
void poolNoEcho(){
    const uint64_t base=0x100000;const size_t bytes=PoolSize*16;
    CHECK(isPoolAddr(base,base,bytes)&&isPoolAddr(base+(PoolSize-1)*16,base,bytes)&&isPoolAddr(base+bytes-1,base,bytes));
    CHECK(!isPoolAddr(base-1,base,bytes)&&!isPoolAddr(base+bytes,base,bytes)&&!isPoolAddr(0,base,bytes)&&!isPoolAddr(base,base,0));
}
void replayProvenance(){
    const uint64_t base=0x100000;const size_t bytes=PoolSize*16;
    CHECK(postOrigin(false,base-1,base,bytes)==PostOrigin::native);
    CHECK(postOrigin(false,base,base,bytes)==PostOrigin::replay);           // a pool address: ours, after the scope or on another thread
    CHECK(postOrigin(true,base-1,base,bytes)==PostOrigin::replay);          // inside our replay call: ours even off the pool range
    CHECK(postOrigin(true,0,0,0)==PostOrigin::replay);
}
}
int main(){
    ring();rtti();joints();owner();talk();sentences();capture();receive();poolNoEcho();replayProvenance();
    std::puts("soundsync ok");if(failures){std::fprintf(stderr,"soundsync: %u failure(s)\n",failures);return 1;}
    return 0;
}
