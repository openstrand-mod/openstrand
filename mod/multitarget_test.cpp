// Multi-Sam targeting lab tooling (multitarget.h) on fake memory: the class names read by the game's reflection, the
// bodies' and the AI's fields link by link, and every check aitarget makes before it calls the game.
#include "multitarget.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
using namespace mod::multitarget;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"multitarget oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
namespace {
constexpr uint64_t Image=0x140000000ULL,Heap=0x20000000ULL;
// Heap objects.
constexpr uint64_t Porter=0x1000,Body=0x3000,Mule=0x5000,PorterObj=0x7000,BodyObj=0x7400,MuleObj=0x7800,Faction1=0x8000,Faction2=0x8400,
    Controller=0x9000,PorterArray=0xa000,BodyArray=0xa400,MuleArray=0xa800,Visual=0xb000,Decoy=0xb400,Component=0xb800,Ai=0x10000;
constexpr uint64_t PorterVt=0x3d7d0d8,BodyVt=0x3d7de48,VisualVt=0x3d19d18,ObjVt=0x3f2ffd0,ControllerVt=0x3d7c000,DecoyVt=0x3dd9750,BadVt=0x3e00000;
struct World {
    std::map<uint64_t,std::vector<uint8_t>> pages;uint64_t cursor=0x5000000;
    uint8_t* at(uint64_t a){auto& p=pages[a&~0xfffULL];if(p.empty())p.resize(0x1000);return p.data()+(a&0xfff);}
    template<class T> void put(uint64_t a,T v){for(size_t i=0;i<sizeof v;++i)*at(a+i)=reinterpret_cast<const uint8_t*>(&v)[i];}
    bool read(uint64_t a,void* out,size_t n) const {
        for(size_t i=0;i<n;++i){auto p=pages.find((a+i)&~0xfffULL);if(p==pages.end())return false;static_cast<uint8_t*>(out)[i]=p->second[(a+i)&0xfff];}
        return true;}
    mod::discovery::Sampler sampler(){
        mod::discovery::Sampler s([this](uint64_t a,void* out,size_t n){return read(a,out,n);},Image);
        s.sections.push_back({Image+0x1000,0x3b00000,true});s.sections.push_back({Image+0x3b01000,0x6000000,false});
        return s;}
    // A class the way the game reflects it: vtable slot 0 = `lea rax,[rip+desc]; ret`, desc+0x40 -> its name.
    void cls(uint64_t vt,const char* name,uint8_t op=0x8d){
        const uint64_t fn=cursor,desc=cursor+0x20,text=cursor+0x80;cursor+=0x100;
        put<uint64_t>(Image+vt,Image+fn);
        put<uint8_t>(Image+fn,0x48);put<uint8_t>(Image+fn+1,op);put<uint8_t>(Image+fn+2,0x05);put<int32_t>(Image+fn+3,int32_t(desc-(fn+7)));put<uint8_t>(Image+fn+7,0xc3);
        put<uint64_t>(Image+desc+0x40,Image+text);
        for(size_t i=0;i<=std::strlen(name);++i)put<char>(Image+text+i,name[i]);}
    void point(uint64_t a,double x,double y,double z){put(a,x);put(a+8,y);put(a+16,z);}
    void entity(uint64_t e,uint64_t vt,uint64_t obj,uint64_t faction,uint64_t array,std::vector<uint64_t> comps,double x){
        put<uint64_t>(Heap+e,Image+vt);point(Heap+e+EntityPosition,x,0,0);put<uint8_t>(Heap+e+EntityFlags,0x01);
        put<uint64_t>(Heap+e+EntityAiObject,Heap+obj);put<uint64_t>(Heap+obj,Image+ObjVt);put<uint64_t>(Heap+obj+AiObjectBack,Heap+e);
        put<uint64_t>(Heap+e+EntityFaction,Heap+faction);
        put<uint32_t>(Heap+e+ComponentCount,uint32_t(comps.size()));put<uint64_t>(Heap+e+ComponentArray,Heap+array);
        for(size_t i=0;i<comps.size();++i)put<uint64_t>(Heap+array+8*i,Heap+comps[i]);}
    World(){
        cls(PorterVt,"DSPlayerEntity");cls(BodyVt,"DSPlayerAKukanEntity");cls(VisualVt,"AIVisualStimulusComponent");cls(ObjVt,"AIControlledEntityInterface");
        cls(ControllerVt,"DSPlayerController");cls(DsComponentVtable,"DSAIIndividualComponent");cls(AiVtable,"DSAIIndividual");cls(DecoyVt,"DSHunterComponent");
        cls(BadVt,"NotAClass",0x8b);   // slot 0 is a load, not the reflection getter
        // Factions: 1 (the porter and the body, index 1), 2 (the MULEs, index 2): MULEs hostile to index 1 only.
        put<int32_t>(Heap+Faction1+FactionIndex,1);put<int32_t>(Heap+Faction2+FactionIndex,2);put<uint8_t>(Heap+Faction2+FactionHostile+1,1);
        entity(Porter,PorterVt,PorterObj,Faction1,PorterArray,{Visual},10);
        put<uint64_t>(Heap+Porter+EntityController,Heap+Controller+ControllerBias);put<uint64_t>(Heap+Controller,Image+ControllerVt);
        entity(Body,BodyVt,BodyObj,Faction1,BodyArray,{},40);
        put<uint64_t>(Heap+Visual,Image+VisualVt);
        // The MULE: a decoy component first (another class with an AI-like layout), then its AI component.
        entity(Mule,0x3db7000,MuleObj,Faction2,MuleArray,{Decoy,Component},100);
        put<uint64_t>(Heap+Decoy,Image+DecoyVt);put<uint64_t>(Heap+Decoy+ComponentAi,Heap+0x30000);put<uint64_t>(Heap+Decoy+ComponentAiAgain,Heap+0x30000);
        put<uint64_t>(Heap+Decoy+ComponentOwner,Heap+Mule);
        put<uint64_t>(Heap+Component,Image+DsComponentVtable);put<uint64_t>(Heap+Component+ComponentOwner,Heap+Mule);
        put<uint64_t>(Heap+Component+ComponentAi,Heap+Ai);put<uint64_t>(Heap+Component+ComponentAiAgain,Heap+Ai);
        put<uint64_t>(Heap+Ai,Image+AiVtable);put<int32_t>(Heap+Ai+AiAlert,2);put<int32_t>(Heap+Ai+AiWanted,3);
        put<uint64_t>(Heap+Ai+AiAlertBy,Heap+MuleObj);put<uint64_t>(Heap+Ai+AiTarget,Heap+PorterObj);
        // Threat slot 3: the porter, in use, perfect; slot 5: the body, a record no longer in use.
        for(uint32_t i=0;i<ThreatCount;++i)put<uint8_t>(Heap+Ai+AiThreats+i*ThreatSize+ThreatFlags,0);
        const uint64_t r3=Heap+Ai+AiThreats+3*ThreatSize,r5=Heap+Ai+AiThreats+5*ThreatSize;
        put<uint64_t>(r3,Heap+PorterObj);put<uint32_t>(r3+ThreatState,3);put<uint8_t>(r3+ThreatFlags,ThreatInUse);put<uint8_t>(r3+ThreatFlags+1,ThreatPerfect);point(r3+ThreatPosition,10,0,0);
        put<uint64_t>(r5,Heap+BodyObj);put<uint8_t>(r5+ThreatFlags,0);
    }
};
bool has(const std::string& t,const char* part){return t.find(part)!=std::string::npos;}
void names(){
    World w;auto s=w.sampler();
    CHECK(className(s,Image,Image+PorterVt)==std::optional<std::string>("DSPlayerEntity"));
    CHECK(className(s,Image,Image+AiVtable)==std::optional<std::string>("DSAIIndividual"));
    CHECK(!className(s,Image,Image+BadVt));                   // not the reflection getter
    CHECK(!className(s,Image,Heap+Porter));                   // not in the image
    CHECK(!className(s,Image,Image+0x3f00000));               // nothing there
}
void bodies(){
    World w;auto s=w.sampler();
    auto p=readTarget(s,Image,Heap+Porter,"porter");
    CHECK(p.name&&*p.name=="DSPlayerEntity"&&p.aiObject&&*p.aiObject==Heap+PorterObj&&p.aiObjectName&&*p.aiObjectName=="AIControlledEntityInterface");
    CHECK(p.factionIndex&&*p.factionIndex==1&&p.controllerName&&*p.controllerName=="DSPlayerController"&&p.has("AIVisualStimulusComponent"));
    auto line=describe(p,Image,{10,0,0});
    CHECK(has(line,"porter entity 20001000 class DSPlayerEntity vt image+3d7d0d8 at 10,0,0 dist 0 flags88 1 dead no ai170 20007000 ai170class AIControlledEntityInterface ai170back entity"));
    CHECK(has(line,"findex 1 hostileto 0000000000000000")&&has(line,"controllerclass DSPlayerController visual yes aural no aicomp no")&&has(line,"components 1: AIVisualStimulusComponent@image+3d19d18"));
    auto b=readTarget(s,Image,Heap+Body,"partner");
    CHECK(has(describe(b,Image,{10,0,0}),"class DSPlayerAKukanEntity")&&has(describe(b,Image,{10,0,0}),"dist 30")&&has(describe(b,Image,{10,0,0}),"visual no")&&has(describe(b,Image,{10,0,0}),"controller 0 controllerclass unreadable"));
    // An unreadable body: every field says so.
    auto gone=readTarget(s,Image,Heap+0x60000,"crowd 0");
    CHECK(has(describe(gone,Image,{0,0,0}),"class unreadable vt unreadable at unreadable")&&has(describe(gone,Image,{0,0,0}),"components unreadable"));
}
void minds(){
    World w;auto s=w.sampler();
    std::vector<Target> bs{readTarget(s,Image,Heap+Porter,"porter"),readTarget(s,Image,Heap+Body,"partner")};
    auto m=readMind(s,Image,Heap+Mule);
    CHECK(m.component&&*m.component==Heap+Component&&m.ai&&*m.ai==Heap+Ai&&m.agree()&&m.owner&&*m.owner==Heap+Mule);
    CHECK(m.threats&&m.threats->size()==1&&(*m.threats)[0].slot==3&&(*m.threats)[0].object==Heap+PorterObj);
    auto line=describe(m,Image,bs);
    CHECK(has(line,"owner entity dead no")&&has(line,"agree yes aivt image+3e11880")&&has(line,"alert 2 wanted 3 alertby 20007800 target body0"));
    CHECK(has(line,"threats 1: [3 body0 state 3 f 2/20 perfect at 10,0,0]"));
    CHECK(hostile(m,bs[0])=="yes");
    Target other=bs[1];other.factionIndex=2;CHECK(hostile(m,other)=="no");
    other.factionIndex=FactionSlots;CHECK(hostile(m,other)=="unreadable");
    CHECK(actorEntity(s,Heap+0x60000)==0);
    w.put<uint64_t>(Heap+0x40000+0x68,Heap+Mule+0x20);CHECK(actorEntity(s,Heap+0x40000)==Heap+Mule);
}
void guards(){
    World w;auto s=w.sampler();
    auto body=readTarget(s,Image,Heap+Body,"partner");std::vector<Target> bs{readTarget(s,Image,Heap+Porter,"porter"),body};
    const std::vector<uint64_t> current{Heap+Porter,Heap+Body};
    auto m=readMind(s,Image,Heap+Mule);
    CHECK(refusal(m,Image).empty());
    CHECK(refusal(Gate{true,true}).empty()&&!refusal(Gate{false,true}).empty()&&!refusal(Gate{true,false}).empty());
    CHECK(refusal(s,Image,body,current).empty());
    CHECK(refusal(s,Image,body,{Heap+Porter})=="the body is gone (run targetinfo again)");
    { auto t=body;t.aiObject=0;CHECK(refusal(s,Image,t,current)=="the body has no +0x170 object"); }
    { auto t=body;t.aiObjectVtable=Heap+0x9999;CHECK(refusal(s,Image,t,current)=="the body's +0x170 object has no vtable in the image"); }
    { auto x=m;x.componentVtable=Image+DecoyVt;CHECK(refusal(x,Image)=="the component is not an AIIndividualComponent"); }
    { auto x=m;x.owner=Heap+Porter;CHECK(refusal(x,Image)=="the component's owner is not the member"); }
    { auto x=m;x.ownerFlags=uint8_t(0x80|0x01);CHECK(refusal(x,Image)=="the member is dead"); }
    { auto x=m;x.aiAgain=Heap+0x30000;CHECK(refusal(x,Image)=="the two AI pointers differ"); }
    { auto x=m;x.aiVtable=Image+DecoyVt;CHECK(refusal(x,Image)=="the AI is not a DSAIIndividual"); }
    // The call itself: one per member that passes, with the member's component and the body's entity.
    std::vector<std::pair<uint64_t,uint64_t>> calls;Alert alert=[&](uint64_t c,uint64_t e){calls.emplace_back(c,e);};
    std::vector<std::string> lines;auto log=[&](const std::string& t){lines.push_back(t);};
    auto o=alertAll(s,Image,Gate{true,true},{m},body,current,bs,alert,log);
    CHECK(o.called==1&&o.refused==0&&calls.size()==1&&calls[0].first==Heap+Component&&calls[0].second==Heap+Body);
    CHECK(lines.size()==1&&has(lines[0],"AITARGET member 20005000 called (hostile yes) after:"));
    calls.clear();lines.clear();
    o=alertAll(s,Image,Gate{false,true},{m},body,current,bs,alert,log);CHECK(o.called==0&&calls.empty()&&has(lines.at(0),"refused: lab only"));
    lines.clear();
    o=alertAll(s,Image,Gate{true,false},{m},body,current,bs,alert,log);CHECK(o.called==0&&calls.empty()&&has(lines.at(0),"not on the game thread"));
    o=alertAll(s,Image,Gate{true,true},{m},body,{Heap+Porter},bs,alert,log);CHECK(o.called==0&&calls.empty());
    o=alertAll(s,Image,Gate{true,true},{m},body,current,bs,Alert{},log);CHECK(o.called==0&&o.refused==1);
    // Another AI on the component since the plan was made.
    { auto was=m;was.ai=Heap+0x30000;lines.clear();
      o=alertAll(s,Image,Gate{true,true},{was},body,current,bs,alert,log);CHECK(o.called==0&&o.refused==1&&calls.empty()&&has(lines.at(0),"the member's objects changed")); }
    // A member that died since: read again, refused.
    { w.put<uint8_t>(Heap+Mule+EntityFlags,0x81);lines.clear();
      o=alertAll(s,Image,Gate{true,true},{m},body,current,bs,alert,log);CHECK(o.called==0&&calls.empty()&&has(lines.at(0),"the member is dead")); }
}
void commands(){
    CHECK(parseInfo("targetinfo run7","run7")==std::optional<uint32_t>(DefaultBodies));
    CHECK(parseInfo("targetinfo 6 run7","run7")==std::optional<uint32_t>(6));
    CHECK(!parseInfo("targetinfo 13 run7","run7")&&!parseInfo("targetinfo 6 run8","run7")&&!parseInfo("targetinfo x run7","run7")&&!parseInfo("targetinfo 6 run7",""));
    auto a=parseTarget("aitarget 12 1 run7","run7");CHECK(a&&a->group==12&&a->body==1&&!a->last);
    auto l=parseTarget("aitarget last 0 run7","run7");CHECK(l&&l->last&&l->body==0&&l->group==0);
    CHECK(!parseTarget("aitarget lastx 0 run7","run7")&&!parseTarget("aitarget last 13 run7","run7"));
    // `last`: the newest live group (the live ww3 run named group 1 while its MULEs were group 14).
    const std::map<uint32_t,bool> groups{{1,false},{3,true},{14,true},{20,false}};
    CHECK(newestLive(groups,[](bool alive){return alive;})==14);
    CHECK(newestLive(std::map<uint32_t,bool>{{2,false}},[](bool alive){return alive;})==0);
    CHECK(!parseTarget("aitarget 0 1 run7","run7")&&!parseTarget("aitarget 12 13 run7","run7")&&!parseTarget("aitarget 12 run7","run7")&&!parseTarget("aitarget 12 1 stimulus run7","run7"));
}
}
int main(){
    names();bodies();minds();guards();commands();
    if(failures){std::fprintf(stderr,"multitarget oracle: %d failures\n",failures);return 1;}
    std::puts("multitarget oracle: PASS");return 0;
}
