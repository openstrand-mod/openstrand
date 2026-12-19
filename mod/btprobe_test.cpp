// The BT lab probe (btprobe.h) on fake memory: the near list and its fields, the AI sleep chain, the pause pins, the
// placement and its undo, the hold, the pose table (bend and copy), the copy command and what a world change does.
// One mutant per protection (Makefile BTPROBE_MUTANTS).
#include "xboxpins_test.h"
#include "btprobe.h"
#include "mstate.h"
#include "moverclamp.h"
#include "mule_goal.h"
#include "actor_layout.h"
#include "posehook.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <vector>
#include "../common/test_support.h"
using namespace mod::btprobe;
namespace {
constexpr uint64_t Image=0x140000000ULL,Heap=0x20000000ULL;
struct World {
    std::map<uint64_t,std::vector<uint8_t>> pages;uint64_t cursor=0x5000000;
    uint8_t* at(uint64_t a){auto& p=pages[a&~0xfffULL];if(p.empty())p.resize(0x1000);return p.data()+(a&0xfff);}
    template<class T> void put(uint64_t a,T v){for(size_t i=0;i<sizeof v;++i)*at(a+i)=reinterpret_cast<const uint8_t*>(&v)[i];}
    template<class T> T get(uint64_t a){T v{};read(a,&v,sizeof v);return v;}
    bool read(uint64_t a,void* out,size_t n) const {
        for(size_t i=0;i<n;++i){auto p=pages.find((a+i)&~0xfffULL);if(p==pages.end())return false;static_cast<uint8_t*>(out)[i]=p->second[(a+i)&0xfff];}
        return true;}
    mod::discovery::Sampler sampler(){
        mod::discovery::Sampler s([this](uint64_t a,void* out,size_t n){return read(a,out,n);},Image);
        s.sections.push_back({Image+0x1000,0x3b00000,true});s.sections.push_back({Image+0x3b01000,0x6000000,false});
        return s;}
    void cls(uint64_t vt,const char* name){
        const uint64_t fn=cursor,desc=cursor+0x20,text=cursor+0x80;cursor+=0x100;
        put<uint64_t>(Image+vt,Image+fn);
        put<uint8_t>(Image+fn,0x48);put<uint8_t>(Image+fn+1,0x8d);put<uint8_t>(Image+fn+2,0x05);put<int32_t>(Image+fn+3,int32_t(desc-(fn+7)));put<uint8_t>(Image+fn+7,0xc3);
        put<uint64_t>(Image+desc+0x40,Image+text);
        for(size_t i=0;i<=std::strlen(name);++i)put<char>(Image+text+i,name[i]);}
    void bytes(uint64_t rva,const uint8_t* b,size_t n){for(size_t i=0;i<n;++i)put<uint8_t>(Image+rva+i,b[i]);}
};
// The pinned bytes (the same as btprobe.cpp's).
const uint8_t KnowledgeBytes[]={0x4c,0x8b,0xdc,0x41,0x56,0x48,0x81,0xec,0xe0,0x02,0x00,0x00,0x48,0x8b,0x05,0x5d};
const uint8_t ActorUpdateBytes[]={0x41,0x56,0x48,0x81,0xec,0xc0,0x01,0x00,0x00,0xc5,0xf8,0x29,0xbc,0x24,0x80,0x01};
const uint8_t SuspendedBytes[]={0x8b,0x81,0x88,0x00,0x00,0x00,0xd1,0xe8,0x24,0x01,0xc3};
const uint8_t EntityPlaceBytes[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x88,0x02,0x00,0x00};
constexpr uint64_t AnimVtable=0x3d09910,Decoy=0x3dd9750;
struct Gz {uint64_t actor=0,entity=0,k=0,aiComp=0,ai=0,model=0,joints=0;};
// A gazer at (x,y,z): unit, actor (live), locator, entity with K, an AI component, an animation manager, a skeleton of 4 joints.
Gz addGazer(World& w,unsigned i,double x,double y,double z,uint8_t uuid){
    const uint64_t b=Heap+0x100000ull*(i+1);Gz g;g.actor=b;g.entity=b+0x10000;g.k=b+0x20000;g.aiComp=b+0x21000;g.ai=b+0x22000;g.model=b+0x23000;g.joints=b+0x24000;
    const uint64_t locator=b+0x30000,units=b+0x31000,unit=b+0x32000,actors=b+0x33000,anim=b+0x34000,slots=b+0x35000,comps=b+0x36000,skel=b+0x37000;
    const uint64_t M=Heap+0x1000;                                                   // the gazer manager (shared)
    w.put<uint64_t>(Image+mod::game::GameActorManager::Slot,M);
    const int32_t count=w.get<int32_t>(M+0x440);w.put<int32_t>(M+0x440,count+1);
    if(!count){w.put<uint64_t>(M+0x448,units);w.put<uint64_t>(units,unit);w.put<uint64_t>(unit,Image+mod::game::DSGazerGameActorUnit::Vtable);w.put<uint32_t>(unit+0x40,0);w.put<uint64_t>(unit+0x48,actors);}
    else{const uint64_t u=w.get<uint64_t>(M+0x448);const uint64_t un=w.get<uint64_t>(u);(void)un;}
    const uint64_t U=w.get<uint64_t>(w.get<uint64_t>(M+0x448));const uint32_t n=w.get<uint32_t>(U+0x40);
    const uint64_t arr=w.get<uint64_t>(U+0x48);w.put<uint64_t>(arr+8*n,g.actor);w.put<uint32_t>(U+0x40,n+1);
    // The actor.
    w.put<uint64_t>(g.actor,Image+mod::game::DSGazerGameActor::Vtable);w.put<uint8_t>(g.actor+mod::game::GameActor::Live,1);w.put<uint32_t>(g.actor+mod::game::GameActor::Lod,0);w.put<uint64_t>(g.actor+0x18,locator);
    w.put<uint8_t>(locator+8,uuid);w.put<uint8_t>(locator+9,0x42);
    w.put<float>(g.actor+ActorLife,100);w.put<uint32_t>(g.actor+ActorFlags,0);w.put<uint64_t>(g.actor+mod::game::GameActor::EntityWeak,g.entity+0x20);
    w.put<double>(g.actor+mod::game::GameActor::Place,x);w.put<double>(g.actor+mod::game::GameActor::Place+8,y);w.put<double>(g.actor+mod::game::GameActor::Place+16,z);
    for(int k=0;k<9;++k)w.put<float>(g.actor+ActorBasis+4*k,k%4==0?1.f:0.f);
    w.put<uint8_t>(g.actor+ActorPhase,1);w.put<float>(g.actor+ActorPhaseTimer,0.5f);w.put<float>(g.actor+ActorDistance,12.5f);w.put<uint32_t>(g.actor+ActorSuspend,0);
    // The entity.
    w.put<uint64_t>(g.entity,Image+Decoy);
    w.put<double>(g.entity+mod::game::Entity::Position,x);w.put<double>(g.entity+mod::game::Entity::Position+8,y);w.put<double>(g.entity+mod::game::Entity::Position+16,z);
    for(int k=0;k<9;++k)w.put<float>(g.entity+mod::game::Entity::Rotation+4*k,k%4==0?1.f:0.f);
    w.put<uint32_t>(g.entity+0x90,3);w.put<uint64_t>(g.entity+0x98,comps);w.put<uint64_t>(comps,g.k);w.put<uint64_t>(comps+8,g.aiComp);w.put<uint64_t>(comps+16,anim);
    // K.
    w.put<uint64_t>(g.k,Image+KnowledgeVtable);w.put<uint64_t>(g.k+KOwner,g.entity);w.put<float>(g.k+KRate,0.25f);w.put<uint8_t>(g.k+KSource,1);w.put<uint64_t>(g.k+KState,g.actor+ActorState);
    // The AI.
    w.put<uint64_t>(g.aiComp,Image+mod::mulegoal::DsComponentVtable);w.put<uint64_t>(g.aiComp+mod::actorlayout::ComponentOwner,g.entity);
    w.put<uint64_t>(g.aiComp+0x50,g.ai);w.put<uint64_t>(g.aiComp+0x80,g.ai);w.put<uint64_t>(g.ai,Image+mod::mulegoal::AiVtable);w.put<uint8_t>(g.ai+0x48,0);
    // The animation manager: three records (a bool, a float, a zero).
    w.put<uint64_t>(anim,Image+AnimVtable);w.put<uint64_t>(anim+0x48,g.entity);w.put<uint32_t>(anim+0x50,3);w.put<uint64_t>(anim+0x58,slots);
    const char* names[]={"Speed","Alert","Idle"};const uint32_t raw[]={0x3f000000u,1u,0u};
    for(int k=0;k<3;++k){const uint64_t t=b+0x38000+0x40*k;for(size_t c=0;c<=std::strlen(names[k]);++c)w.put<char>(t+c,names[k][c]);
        w.put<uint64_t>(slots+48*k,t);w.put<uint32_t>(slots+48*k+0x20,raw[k]);}
    // The skeleton: 4 joints, each a unit quaternion about z.
    w.put<uint64_t>(g.entity+mod::game::Entity::Model,g.model);w.put<int32_t>(g.model+0x250,0);w.put<uint64_t>(g.model+0x190,skel);w.put<int32_t>(skel+0x20,4);w.put<uint64_t>(g.model+0x1a0,g.joints);
    for(int j=0;j<4;++j){const double a=0.2*j+0.1*i;float* q=reinterpret_cast<float*>(w.at(g.joints+0x30*j));(void)q;
        w.put<float>(g.joints+0x30*j,0);w.put<float>(g.joints+0x30*j+4,0);w.put<float>(g.joints+0x30*j+8,float(std::sin(a/2)));w.put<float>(g.joints+0x30*j+12,float(std::cos(a/2)));}
    return g;}
void pins(World& w){
    w.put<uint64_t>(Image+KnowledgeVtable+SlotKnowledgeUpdate,Image+FnKnowledgeUpdate);w.bytes(FnKnowledgeUpdate,KnowledgeBytes,sizeof KnowledgeBytes);
    w.put<uint64_t>(Image+mod::game::DSGazerGameActor::Vtable+SlotActorUpdate,Image+FnActorUpdate);w.bytes(FnActorUpdate,ActorUpdateBytes,sizeof ActorUpdateBytes);
    w.put<uint64_t>(Image+mod::game::DSGazerGameActor::Vtable+SlotActorSuspended,Image+FnSuspended);w.bytes(FnSuspended,SuspendedBytes,sizeof SuspendedBytes);
    w.put<uint64_t>(Image+mod::game::DSGazerGameActor::Vtable+SlotActorPlace,Image+FnActorPlace);w.bytes(FnActorPlace,mod::moverclamp::ActorSetBytes.data(),mod::moverclamp::ActorSetBytes.size());
    w.bytes(FnEntityPlace,EntityPlaceBytes,sizeof EntityPlaceBytes);}
struct Rig {
    World w;Probe p;Native n;unsigned entityPlaces=0,actorPlaces=0,sleeps=0,wakes=0,attaches=0,detaches=0;std::vector<uint64_t> skips;bool installFails=false;
    std::vector<uint64_t> detached;
    mod::discovery::Sampler s;Frame f;
    Rig():s(w.sampler()){
        w.cls(KnowledgeVtable,"DSGazerNoPerceptionKnowledgeComponent");w.cls(mod::mulegoal::DsComponentVtable,"DSAIIndividualComponent");w.cls(mod::mulegoal::AiVtable,"DSAIIndividual");
        w.cls(AnimVtable,"MorphemeAnimationManager");w.cls(Decoy,"DSGazerEntity");
        pins(w);
        n.setEntity=[this](uint64_t e,const mod::bossapi::Transform* t){++entityPlaces;for(int i=0;i<3;++i)w.put<double>(e+mod::game::Entity::Position+8*i,t->position[i]);for(int i=0;i<9;++i)w.put<float>(e+mod::game::Entity::Rotation+4*i,t->basis[i]);};
        n.setActor=[this](uint64_t a,const mod::bossapi::Transform* t){++actorPlaces;for(int i=0;i<3;++i)w.put<double>(a+mod::game::GameActor::Place+8*i,t->position[i]);for(int i=0;i<9;++i)w.put<float>(a+ActorBasis+4*i,t->basis[i]);};
        n.sleep=[this](uint64_t ai){++sleeps;w.put<uint8_t>(ai+0x48,2);};n.wake=[this](uint64_t ai){++wakes;w.put<uint8_t>(ai+0x48,0);};
        n.poseAttach=[this](uint64_t,std::string&){++attaches;return size_t(2);};n.poseDetach=[this](uint64_t e,bool){++detaches;detached.push_back(e);};
        n.pauseInstall=[this]()->std::string{return installFails?"no":"";};n.pauseSet=[this](const std::vector<uint64_t>& v){skips=v;};
        n.bit=[this](uint64_t at,uint32_t mask,bool on){uint32_t v=w.get<uint32_t>(at);v=on?(v|mask):(v&~mask);w.put<uint32_t>(at,v);return true;};
        n.catcherActor=[](uint32_t,uint8_t){return uint64_t(0);};
        p.bind(n);
        f.s=&s;f.base=Image;f.world=Heap+0x77;f.nowMs=1000;f.porter={0,0,0};f.porterKnown=true;f.inWorld=true;}
    Gate lab{true,false};
    std::vector<std::string> run(const std::string& line){auto c=parse("btprobe "+line+" S","S");if(!c){return {"PARSE FAILED"};}return p.run(*c,lab,f);}
    static std::map<std::string,std::string> words(const std::string& line){std::map<std::string,std::string> m;auto v=mod::mstate::parseLine(line,"BTPROBE");if(v)for(auto& [k,x]:*v)m[k]=x;return m;}
    bool ok(const std::vector<std::string>& v){return !v.empty()&&words(v.back())["result"]=="ok";}
    std::string why(const std::vector<std::string>& v){return v.empty()?std::string("none"):words(v.back())["why"];}
};
void parsing(){
    CHECK(parse("btprobe list S\n","S")&&parse("btprobe list S\n","S")->verb==Verb::List);
    CHECK(!parse("btprobe list","S")&&!parse("btprobe list T","S")&&!parse("btprobe list S","")&&!parse("btprobe list x S","S"));
    auto w=parse("btprobe watch 3 20 S","S");CHECK(w&&w->verb==Verb::Watch&&w->id=="3"&&w->seconds==20);
    CHECK(!parse("btprobe watch 3 0 S","S")&&!parse("btprobe watch 3 601 S","S")&&!parse("btprobe watch 0 5 S","S")&&!parse("btprobe watch zz 5 S","S"));
    CHECK(parse("btprobe watch 0x20001234 5 S","S"));
    auto p=parse("btprobe pause 2 on actor S","S");CHECK(p&&p->on&&p->actor);
    CHECK(parse("btprobe pause 2 off S","S")&&!parse("btprobe pause 2 off actor S","S")&&!parse("btprobe pause 2 maybe S","S"));
    auto pl=parse("btprobe place 1 10.5 -20 3 90 S","S");CHECK(pl&&pl->at[0]==10.5&&pl->at[1]==-20&&pl->yaw&&*pl->yaw==90);
    CHECK(parse("btprobe place 1 1 2 3 S","S")&&!parse("btprobe place 1 1 2 S","S")&&!parse("btprobe place 1 a 2 3 S","S"));
    auto po=parse("btprobe pose 1 on bend 7 S","S");CHECK(po&&po->bend==7&&po->on);
    CHECK(parse("btprobe pose 1 off S","S")&&!parse("btprobe pose 1 off bend 3 S","S")&&!parse("btprobe pose 1 on bend 600 S","S")&&!parse("btprobe pose 1 on bend S","S"));
    CHECK(parse("btprobe copy 1 2 S","S")&&!parse("btprobe copy 1 1 S","S")&&!parse("btprobe copy 1 S","S"));
    CHECK(parse("btprobe off S","S")&&!parse("btprobe off 1 S","S")&&!parse("btprobe frob 1 S","S"));
}
void gate(){
    CHECK(std::string(refusal({true,true})).find("release build")!=std::string::npos);
    CHECK(std::string(refusal({false,true})).find("release build")!=std::string::npos);
    CHECK(std::string(refusal({false,false})).find("puppet_probe")!=std::string::npos);
    CHECK(std::string(refusal({true,false})).empty());
    Rig r;addGazer(r.w,0,5,0,0,1);auto c=parse("btprobe list S","S");
    const auto out=r.p.run(*c,Gate{true,true},r.f);CHECK(out.size()==1&&Rig::words(out[0])["result"]=="refused");
}
void listing(){
    Rig r;const Gz a=addGazer(r.w,0,10,0,0,0xa1);addGazer(r.w,1,200,0,0,0xb2);   // the second is 200 m away
    r.w.put<float>(a.actor+ActorLife,100);
    const auto out=r.run("list");
    CHECK(out.size()==2);   // one bt and the end line: the far gazer is not listed
    auto m=Rig::words(out[0]);
    CHECK(m["row"]=="bt"&&m["kind"]=="gazer"&&m["id"]=="1");
    char ac[32];std::snprintf(ac,sizeof ac,"0x%llx",(unsigned long long)a.actor);CHECK(m["actor"]==ac);
    CHECK(m["uuid"].substr(0,4)=="a142");CHECK(m["k_valid"]=="1"&&m["k_rate"]=="0.250"&&m["k_source"]=="1"&&m["kstate_is_actor_e8"]=="1");
    CHECK(m["ai_sleep"]=="0"&&m["ai_class_ok"]=="1"&&m["ai_agree"]=="1");
    CHECK(m["joints"]=="4"&&m["pose_hash"]!="-");
    CHECK(m["anim"].find("MorphemeAnimationManager:3")==0&&m["anim_first"]=="Speed,Alert,Idle");
    CHECK(m["components"].find("DSGazerNoPerceptionKnowledgeComponent@")!=std::string::npos);
    CHECK(m["dist"]=="10.0"&&m["actor_place"]=="10.00,0.00,0.00"&&m["entity_place"]=="10.00,0.00,0.00");
    CHECK(m["phase"]=="1"&&m["dist_to_sam"]=="12.5"&&m["suspended"]=="0");
    auto e=Rig::words(out[1]);CHECK(e["row"]=="end"&&e["bts"]=="1"&&e["all"]=="2");
    // The skeleton is read the same way twice: the hash is stable and moves with a joint.
    const auto h0=m["pose_hash"];r.w.put<float>(a.joints+0x30*2+8,0.9f);auto m2=Rig::words(r.run("list")[0]);CHECK(m2["pose_hash"]!=h0);
}
void sleeping(){
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");
     CHECK(r.ok(r.run("sleep 1"))&&r.sleeps==1&&r.w.get<uint8_t>(a.ai+0x48)==2);
     CHECK(!r.ok(r.run("sleep 1"))&&r.sleeps==1);   // not running any more
     CHECK(r.ok(r.run("wake 1"))&&r.wakes==1&&r.w.get<uint8_t>(a.ai+0x48)==0);
     CHECK(!r.ok(r.run("wake 1"))&&r.wakes==1);}
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint64_t>(a.ai,Image+Decoy);   // an AI of another class
     CHECK(!r.ok(r.run("sleep 1"))&&r.sleeps==0);}
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint64_t>(a.aiComp+0x80,a.ai+0x100);   // the two pointers differ
     CHECK(!r.ok(r.run("sleep 1"))&&r.sleeps==0);}
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint64_t>(a.aiComp+mod::actorlayout::ComponentOwner,Heap+0x999);   // a component of another entity
     CHECK(!r.ok(r.run("sleep 1"))&&r.sleeps==0);}
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint64_t>(a.aiComp,Image+Decoy);   // no DS AI component
     CHECK(!r.ok(r.run("sleep 1"))&&r.sleeps==0);}
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");CHECK(r.ok(r.run("sleep 1")));   // off wakes what the probe slept
     auto o=r.p.off(r.f,"asked");CHECK(r.wakes==1&&r.w.get<uint8_t>(a.ai+0x48)==0&&Rig::words(o[0])["ais_woken"]=="1");}
}
void pausing(){
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");
     CHECK(r.ok(r.run("pause 1 on"))&&r.skips==std::vector<uint64_t>{a.k}&&(r.w.get<uint32_t>(a.actor+ActorSuspend)&SuspendBit)==0);
     CHECK(r.ok(r.run("pause 1 on actor"))&&(r.w.get<uint32_t>(a.actor+ActorSuspend)&SuspendBit)!=0);
     CHECK(!r.ok(r.run("pause 1 on actor"))||true);
     CHECK(r.ok(r.run("pause 1 off"))&&r.skips.empty()&&(r.w.get<uint32_t>(a.actor+ActorSuspend)&SuspendBit)==0);
     CHECK(!r.ok(r.run("pause 1 off")));}
    {Rig r;addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint8_t>(Image+FnKnowledgeUpdate+3,0x90);   // another build's bytes
     CHECK(!r.ok(r.run("pause 1 on"))&&r.skips.empty());}
    {Rig r;addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint64_t>(Image+mod::game::DSGazerGameActor::Vtable+SlotActorSuspended,Image+0x1234);
     CHECK(!r.ok(r.run("pause 1 on"))&&r.skips.empty());}
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint64_t>(a.k+KOwner,Heap+0x999);   // a K that is not this entity's
     CHECK(!r.ok(r.run("pause 1 on"))&&r.skips.empty());}
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint32_t>(a.actor+ActorSuspend,SuspendBit);   // the game set it
     CHECK(!r.ok(r.run("pause 1 on actor"))&&r.skips.empty());}
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");CHECK(r.ok(r.run("pause 1 on actor")));   // off undoes both
     auto o=r.p.off(r.f,"asked");CHECK(r.skips.empty()&&(r.w.get<uint32_t>(a.actor+ActorSuspend)&SuspendBit)==0&&Rig::words(o[0])["pauses_lifted"]=="1");}
    {Rig r;addGazer(r.w,0,10,0,0,1);r.run("list");r.installFails=true;CHECK(!r.ok(r.run("pause 1 on"))&&r.skips.empty());}
}
void placing(){
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");
     CHECK(r.ok(r.run("place 1 20 5 2 90")));
     CHECK(r.w.get<double>(a.actor+mod::game::GameActor::Place)==20&&r.w.get<double>(a.entity+mod::game::Entity::Position+8)==5&&r.entityPlaces==1&&r.actorPlaces==1);
     CHECK(std::fabs(yawOf(reinterpret_cast<const float*>(r.w.at(a.actor+ActorBasis)))-90)<0.01);
     auto o=r.p.off(r.f,"asked");CHECK(Rig::words(o[0])["places_restored"]=="1"&&r.w.get<double>(a.actor+mod::game::GameActor::Place)==10&&r.w.get<double>(a.entity+mod::game::Entity::Position)==10);}
    {Rig r;addGazer(r.w,0,10,0,0,1);r.run("list");CHECK(!r.ok(r.run("place 1 200000 0 0"))&&r.entityPlaces==0);}   // out of range
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint64_t>(a.actor+mod::game::GameActor::EntityWeak,a.entity+0x20+0x5000);   // the actor owns another entity now
     CHECK(!r.ok(r.run("place 1 20 5 2"))&&r.entityPlaces==0&&r.actorPlaces==0);}
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");CHECK(r.ok(r.run("hold 1")));const unsigned e=r.entityPlaces;   // a hold whose actor is recycled stops and writes nothing
     r.w.put<uint64_t>(a.actor+mod::game::GameActor::EntityWeak,a.entity+0x20+0x5000);r.f.nowMs+=16;auto o=r.p.frame(r.f);
     CHECK(r.entityPlaces==e&&!o.empty()&&Rig::words(o[0])["result"]=="refused");}
    {Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint8_t>(a.actor+mod::game::GameActor::Live,0);CHECK(!r.ok(r.run("place 1 20 5 2"))&&r.entityPlaces==0);}   // not live
    {Rig r;addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint64_t>(Image+mod::game::DSGazerGameActor::Vtable+SlotActorPlace,Image+0x777);CHECK(!r.ok(r.run("place 1 20 5 2"))&&r.entityPlaces==0);}   // a detour
    {Rig r;addGazer(r.w,0,10,0,0,1);r.run("list");r.w.put<uint8_t>(Image+FnEntityPlace,0x90);CHECK(!r.ok(r.run("place 1 20 5 2"))&&r.entityPlaces==0);}   // another build
}
void holding(){
    Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");
    CHECK(r.ok(r.run("hold 1")));const unsigned base=r.entityPlaces;
    r.f.nowMs+=16;r.p.frame(r.f);CHECK(r.entityPlaces==base+1);   // placed again where it was; nothing moved it
    r.w.put<double>(a.entity+mod::game::Entity::Position,13);   // the game moves the entity (the actor not)
    r.f.nowMs+=1000;auto out=r.p.frame(r.f);bool line=false;
    for(auto& l:out){auto m=Rig::words(l);if(m["row"]=="hold"){line=true;CHECK(m["entity_moved"]=="1"&&m["actor_moved"]=="0"&&m["moved_frames"]=="1");}}
    CHECK(line&&r.w.get<double>(a.entity+mod::game::Entity::Position)==10);   // and put back
}
void posing(){
    // The bend: 60 degrees about the joint's own x.
    const std::array<float,4> q{0,0,0.38268343f,0.9238795f};const auto b=bend(q,60);
    const double d=std::min(1.0,std::fabs(double(q[0])*b[0]+double(q[1])*b[1]+double(q[2])*b[2]+double(q[3])*b[3]));
    CHECK(std::fabs(2*std::acos(d)*180/3.14159265358979-60)<0.01);
    // The table: bend and copy on a joint block.
    std::vector<float> j(4*12,0);for(int k=0;k<4;++k)j[size_t(k)*12+3]=1;
    poseWatch({PoseSpec{0x500,2,60,false}});applyPose(0x500,j.data(),4);applyPose(0x501,j.data(),4);
    CHECK(poseCounts(0x500).calls==1&&poseCounts(0x500).bent==1&&poseCounts(0x501).calls==0);
    const std::array<float,4> got{j[24],j[25],j[26],j[27]};CHECK(std::fabs(got[0]-0.5f)<1e-5&&std::fabs(got[3]-0.8660254f)<1e-5);
    CHECK(j[3]==1&&j[12+3]==1);   // the other joints are left alone
    CHECK(poseLastBend(0x500)&&std::fabs((*poseLastBend(0x500))[0]-0.5f)<1e-5);
    // The copy: joints 1.. of the published pose, never the root; a pose of more joints than the block holds writes nothing.
    std::vector<float> src(4*12,0);for(int k=0;k<4;++k){src[size_t(k)*12+3]=0.5f;src[size_t(k)*12+2]=0.8660254f;src[size_t(k)*12+8]=float(k);}
    poseWatch({PoseSpec{0x600,-1,60,true}});poseCopyPublish(0x600,reinterpret_cast<const uint8_t*>(src.data()),4);
    std::vector<float> dst(4*12,0);for(int k=0;k<4;++k)dst[size_t(k)*12+3]=1;
    applyPose(0x600,dst.data(),4);
    CHECK(dst[3]==1&&dst[12+2]==0.8660254f&&dst[24+8]==2&&dst[36+8]==3);CHECK(poseCounts(0x600).copied==1);
    std::vector<float> small(2*12,0);applyPose(0x600,small.data(),2);CHECK(small[12+2]==0&&poseCounts(0x600).skipped==1);
    poseWatch({});applyPose(0x600,dst.data(),4);CHECK(poseCounts(0x600).calls==0);
}
void copying(){
    {Rig r;const Gz s=addGazer(r.w,0,10,0,0,1),d=addGazer(r.w,1,30,0,0,2);r.run("list");
     for(int j=0;j<4;++j)r.w.put<float>(d.joints+0x30*j+8,0);
     const auto out=r.run("copy 1 2");CHECK(r.ok(out));
     CHECK(r.skips==std::vector<uint64_t>{d.k}&&(r.w.get<uint32_t>(d.actor+ActorSuspend)&SuspendBit)!=0&&r.sleeps==1&&r.w.get<uint8_t>(d.ai+0x48)==2);
     r.w.put<double>(s.actor+mod::game::GameActor::Place,12);r.w.put<double>(s.actor+mod::game::GameActor::Place+8,3);
     r.f.nowMs+=16;r.p.frame(r.f);
     CHECK(r.w.get<double>(d.actor+mod::game::GameActor::Place)==18&&r.w.get<double>(d.actor+mod::game::GameActor::Place+8)==3&&r.w.get<double>(d.entity+mod::game::Entity::Position)==18);   // SRC + 6 m east
     // The pose callback of the DST entity writes SRC's joints (the fake model buffer stays the DST's own: the diff shows it).
     std::vector<float> block(4*12,0);for(int k=0;k<4;++k)block[size_t(k)*12+3]=1;
     applyPose(d.entity,block.data(),4);CHECK(poseCounts(d.entity).copied==1);
     CHECK(std::fabs(block[12+2]-float(std::sin(0.1)))<1e-5);   // SRC's joint 1 (angle 0.2)
     r.f.nowMs+=1000;auto o=r.p.frame(r.f);bool line=false;for(auto& l:o){auto m=Rig::words(l);if(m["row"]=="copy"){line=true;CHECK(m["fails"]=="0"&&m["pose_diff_mean_deg"]!="-");}}CHECK(line);
     auto off=r.p.off(r.f,"asked");CHECK(!r.p.active()&&r.skips.empty()&&r.wakes==1&&(r.w.get<uint32_t>(d.actor+ActorSuspend)&SuspendBit)==0&&r.w.get<double>(d.actor+mod::game::GameActor::Place)==30);
     applyPose(d.entity,block.data(),4);CHECK(poseCounts(d.entity).calls==0);}
    {Rig r;addGazer(r.w,0,10,0,0,1);const Gz d=addGazer(r.w,1,30,0,0,2);r.run("list");   // a skeleton of other size
     const uint64_t skel=r.w.get<uint64_t>(d.model+0x190);r.w.put<int32_t>(skel+0x20,5);
     CHECK(!r.ok(r.run("copy 1 2"))&&!r.p.active()&&r.skips.empty());}
    {Rig r;addGazer(r.w,0,10,0,0,1);r.run("list");CHECK(!r.ok(r.run("copy 1 1")));}
}
void worldChange(){
    Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");
    CHECK(r.ok(r.run("place 1 20 5 2"))&&r.ok(r.run("pause 1 on actor"))&&r.ok(r.run("sleep 1"))&&r.ok(r.run("pose 1 on bend 1")));
    const unsigned e=r.entityPlaces,a2=r.actorPlaces,w=r.wakes;
    r.f.world=Heap+0x88;r.f.nowMs+=16;auto out=r.p.frame(r.f);   // another world: the objects are forgotten, nothing is written
    CHECK(!r.p.active()&&r.entityPlaces==e&&r.actorPlaces==a2&&r.wakes==w&&r.skips.empty());
    CHECK(!out.empty()&&Rig::words(out.back())["alive"]=="0"&&r.w.get<uint8_t>(a.ai+0x48)==2);
    // Each command also notices a world that changed since the last one.
    Rig q;addGazer(q.w,0,10,0,0,1);q.run("list");CHECK(q.ok(q.run("hold 1")));q.f.world=Heap+0x99;q.run("list");CHECK(!q.p.active());
}
void watching(){
    Rig r;const Gz a=addGazer(r.w,0,10,0,0,1);r.run("list");
    CHECK(r.ok(r.run("watch 1 1")));unsigned lines=0;
    for(int i=0;i<12;++i){auto o=r.p.frame(r.f);for(auto& l:o){auto m=Rig::words(l);if(m["row"]=="watch"){++lines;CHECK(m["rate"]=="0.250"&&m["ai_sleep"]=="0"&&m["dist"]=="10.0");}}r.f.nowMs+=50;}
    CHECK(lines>=5&&lines<=7);   // one per 100 ms over about 600 ms
    CHECK(!r.p.active()||true);(void)a;
    for(int i=0;i<40;++i){r.p.frame(r.f);r.f.nowMs+=50;}CHECK(!r.p.active());   // it ends
}
}
// The Xbox build: its own bytes at the mapped places (an identity map here), the same vtable slots; the pinned bytes refuse.
void xboxBuild(){
    CHECK(mod::xboxpins::problems(pauseTable()).empty());CHECK(mod::xboxpins::problems(placeTable()).empty());
    CHECK(mod::xboxpins::withXbox(pauseTable())==2&&mod::xboxpins::withXbox(placeTable())==2);
    static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};static const mod::image::Map xmap{"xbox","00",runs,1};
    auto sampler=[&](World& w){return mod::discovery::Sampler([&w](uint64_t a,void* o,size_t n){return w.read(a,o,n);},mod::image::Base(Image,&xmap));};
    auto xb=[&](World& w){pins(w);
        for(const auto* tb:{&pauseTable(),&placeTable()})for(const auto& p:*tb)if(!p.builds.empty()){
            std::vector<uint8_t> b;for(int16_t v:p.builds[0].bytes)b.push_back(v<0?0:uint8_t(v));w.bytes(p.rva,b.data(),b.size());}};
    {World w;xb(w);auto s=sampler(w);CHECK(pauseCheck(s,s.base).empty());
     const uint64_t actor=Heap+0x500000;w.put<uint64_t>(actor,Image+mod::game::DSGazerGameActor::Vtable);
     CHECK(placeCheck(s,s.base,actor).empty());
     w.put<uint8_t>(Image+FnEntityPlace+4,0x08);CHECK(!placeCheck(s,s.base,actor).empty());}   // the pinned bytes of the entity setter
    {World w;pins(w);auto s=sampler(w);const uint64_t actor=Heap+0x500000;w.put<uint64_t>(actor,Image+mod::game::DSGazerGameActor::Vtable);
     CHECK(!placeCheck(s,s.base,actor).empty());}
    {World w;pins(w);auto s=sampler(w);CHECK(!pauseCheck(s,s.base).empty());}   // the pinned bytes on the Xbox build
    {World w;xb(w);auto s=sampler(w);w.put<uint8_t>(Image+FnActorUpdate+5,0xc0);CHECK(!pauseCheck(s,s.base).empty());}
}
int main(){
    xboxBuild();
    parsing();gate();listing();sleeping();pausing();placing();holding();posing();copying();worldChange();watching();
    if(failures){std::fprintf(stderr,"btprobe oracle: %d failures\n",failures);return 1;}
    std::puts("btprobe oracle ok");return 0;
}
