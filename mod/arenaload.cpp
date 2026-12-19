#include "arenaload.h"
#include "image.h"
#include "census.h"
#include "codepins.h"
#include <algorithm>
#include <iomanip>
#include <sstream>
namespace mod::arenaload {
namespace {
template<class T> bool rd(const discovery::Sampler& s,uint64_t a,T& v){return s.readStrict(a,&v,sizeof v);}
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
std::string text(const Uuid& u){return arenaplan::hexUuid(u);}
std::string num(double v){std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<v;return o.str();}
const char* name(Boss b){return b==Boss::Titan?"titan":"whale";}
const arenakinds::KindInfo& kindInfo(const Api& api,Kind k){
    if(api.lookupKind)if(const auto* p=api.lookupKind(k))return *p;
    return arenakinds::info(k);
}
std::optional<Kind> commandKind(const Command& c){
    if(c.kind)return c.kind;
    if(c.boss)return arenakinds::ofBoss(*c.boss);
    return std::nullopt;
}
Storage storageOf(const Api& api,const arenakinds::KindInfo& info){
    if(api.storageFor)return api.storageFor(info.kind);
    if(info.planBoss&&api.storage)return api.storage(*info.planBoss);
    return {};
}
Uuid uuid(const char* digits){Uuid u{};for(size_t i=0;i<16;++i)u[i]=uint8_t(std::stoul(std::string(digits+2*i,2),nullptr,16));return u;}
bool zero(const Uuid& u){return std::all_of(u.begin(),u.end(),[](uint8_t b){return b==0;});}
// The Xbox app's build (another compile; docs/design/xbox.md) has the same functions at the map's places with their own
// prologues: its bytes cover the same instructions, rip displacements (all the security cookie, the Xbox pair of
// 0x4f61030) as -1. Same arguments in the same registers (rcx/rdx/r8/r9 as below), same members (+0x330, +0x99).
// Scene_ExportedSetForcedActivation and the stream link are byte for byte the same (the force's jmp rel32 reaches the
// reevaluate's Xbox pair through the map).
const codepins::Pin ForcePin{"Scene.SetForcedActivation",ForceFn,{0x48,0x85,0xc9,0x74,0x0b,0x88,0x91,0x30,0x03,0x00,0x00,0xe9,0xc0,0xe8,0xff,0xff}};
// mov [rsp+0x10],rbx; push rdi; sub rsp,0x50; mov rax,[rip+cookie] (the Xbox prologue saves no rsi)
const codepins::Pin ReevaluatePin{"Scene reevaluate",Reevaluate,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x50,0x48},
    {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1}}}};
// mov [rsp+0x20],rbx; push rbp; push rsi; push rdi; sub rsp,0x50; mov rax,[rip+cookie]
const codepins::Pin LargePin{"large mission scene activation",ActivateLarge,{0x40,0x53,0x57,0x41,0x56,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x10,0xa0,0xb9,0x01},
    {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1}}}};
// mov [rsp+0x18],rbx; mov [rsp+0x20],rbp; push rsi; push rdi; push r14; sub rsp,0x50; mov rax,[rip+cookie]
const codepins::Pin FreePin{"free mission scene activation",ActivateFree,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0xcd},
    {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1}}}};
const codepins::Pin LinkPin{"stream link",StreamLinkFn,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57}};
// the same instructions; only the je rel8 to the function's ret differs (0x1c: the Xbox build jumps straight to the
// release and tail-calls the request without zeroing r9, its request takes three arguments)
const codepins::Pin AskPin{"stream ask",StreamAskFn,{0x48,0x8b,0x02,0x4c,0x8b,0x08,0x4d,0x85,0xc9,0x74,0x20,0x49,0x83,0x79,0x10,0x00},
    {{"xbox",{0x48,0x8b,0x02,0x4c,0x8b,0x08,0x4d,0x85,0xc9,0x74,0x1c,0x49,0x83,0x79,0x10,0x00}}}};
// push rbp; push r12; push r15; sub rsp,0x60; mov rax,[rip+cookie]
const codepins::Pin RequestPin{"stream request",StreamRequestFn,{0x40,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,0x9f,0x1e,0x18},
    {{"xbox",{0x40,0x55,0x41,0x54,0x41,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0x05,-1,-1,-1,-1}}}};
// push rsi; push r15; sub rsp,0x68; cmp byte [rcx+0x99],0
const codepins::Pin ReleasePin{"stream release",StreamReleaseFn,{0x40,0x56,0x41,0x54,0x48,0x81,0xec,0x88,0x00,0x00,0x00,0x80,0xb9,0x99,0x00,0x00},
    {{"xbox",{0x40,0x56,0x41,0x57,0x48,0x83,0xec,0x68,0x80,0xb9,0x99,0x00,0x00,0x00,0x00}}}};
// push rbp; push rdi; sub rsp,0x48; cmp byte [rcx+0x99],0; mov rdi,rdx
const codepins::Pin UnlinkPin{"stream unlink",StreamUnlinkFn,{0x40,0x56,0x57,0x48,0x83,0xec,0x28,0x80,0xb9,0x99,0x00,0x00,0x00,0x00,0x48,0x8b},
    {{"xbox",{0x40,0x55,0x57,0x48,0x83,0xec,0x48,0x80,0xb9,0x99,0x00,0x00,0x00,0x00,0x48,0x8b,0xfa}}}};
bool pinned(const discovery::Sampler& s,const codepins::Pin& p){
#ifdef MUTANT_ARENALOAD_PIN
    (void)s;(void)p;return true;
#else
    return codepins::check(s,{p}).empty();
#endif
}
// One Scene, every field the update's decision reads. False: unreadable, or not the Scene class.
struct Row {uint64_t at=0,parent=0,condition=0,extension=0,context=0;Uuid uuid{},original{};std::array<double,3> position{};
    int32_t type=0,children=0;uint8_t stream=0,step=0,active=0,enabled=0,started=0,wanted=0,forced=0,autoStart=0,loadingScreen=0,
    conditionResult=0,dsType=0xff,open=0,boost=0;std::array<uint64_t,3> facts{};std::array<uint8_t,3> forces{};float radius=0,encounter=0,hint=0;};
bool row(const discovery::Sampler& s,uint64_t at,Row& r){
    uint64_t vt=0;r=Row{};r.at=at;
    if(!at||!rd(s,at,vt))return false;
#ifndef MUTANT_ARENALOAD_CLASS
    if(vt!=s.base+SceneClass&&vt!=s.base+SceneResourceClass)return false;
#endif
    if(!rd(s,at+SceneUuid,r.uuid)||!rd(s,at+SceneOriginal,r.original)||!rd(s,at+ScenePosition,r.position)||!rd(s,at+SceneParent,r.parent)||
       !rd(s,at+SceneChildCount,r.children)||!rd(s,at+SceneAutoStart,r.autoStart)||!rd(s,at+SceneStream,r.stream)||
       !rd(s,at+SceneLoadingScreen,r.loadingScreen)||!rd(s,at+SceneEncounter,r.encounter)||!rd(s,at+SceneRadius,r.radius)||
       !rd(s,at+SceneType,r.type)||!rd(s,at+SceneCondition,r.condition)||!rd(s,at+SceneConditionResult,r.conditionResult)||
       !rd(s,at+SceneEnabled,r.enabled)||!rd(s,at+SceneOpen,r.open)||!rd(s,at+SceneBoost,r.boost)||!rd(s,at+SceneStarted,r.started)||!rd(s,at+SceneWanted,r.wanted)||
       !rd(s,at+SceneExtension,r.extension)||!rd(s,at+SceneActive,r.active)||!rd(s,at+SceneForced,r.forced)||!rd(s,at+SceneStep,r.step)||
       !rd(s,at+SceneForceUnloadFact,r.facts)||!rd(s,at+SceneForceContext,r.context)||!rd(s,at+SceneHintRadius,r.hint)||
       !rd(s,at+SceneForceUnload,r.forces))return false;
    if(r.extension&&!rd(s,r.extension+0x28,r.dsType))r.dsType=0xff;   // a DSSceneExtensionParameter's DSSceneType (0x3458730)
    return true;
}
struct Tree {uint64_t manager=0;uint32_t state=0;std::vector<uint64_t> roots,all;};
bool tree(const discovery::Sampler& s,Tree& t,std::string& why){
    t=Tree{};int32_t roots=0,all=0;uint64_t rootArray=0,allArray=0;
    if(!rd(s,s.base+ManagerSlot,t.manager)||!t.manager){why="no scene manager";return false;}
    if(!rd(s,t.manager+ManagerState,t.state)||!rd(s,t.manager+RootCount,roots)||!rd(s,t.manager+RootArray,rootArray)||
       !rd(s,t.manager+AllCount,all)||!rd(s,t.manager+AllArray,allArray)){why="scene manager unreadable";return false;}
    if(roots<0||all<0||uint32_t(roots)>MaxScenes||uint32_t(all)>MaxScenes){why="scene manager counts implausible ("+std::to_string(roots)+" roots, "+std::to_string(all)+" scenes)";return false;}
    t.roots.resize(size_t(roots));t.all.resize(size_t(all));
    if((roots&&!s.readStrict(rootArray,t.roots.data(),8*size_t(roots)))||(all&&!s.readStrict(allArray,t.all.data(),8*size_t(all)))){why="scene lists unreadable";return false;}
    return true;
}
// The actor manager's unit that names this resource object (unit+0x80; 0x22facd0 makes none while one does): 0 when none.
uint64_t unitOf(const discovery::Sampler& s,uint64_t resource,uint32_t* pool){
    const auto list=census::Census::take(s,s.base);   // the actor census's one walk and bound (census.h)
    for(const auto& e:list.units()){const uint64_t u=e.address;uint64_t r=0;if(u&&rd(s,u+game::GameActorUnit::Resource,r)&&r==resource){if(pool)rd(s,u+game::GameActorUnit::ActorCount,*pool);return u;}}
    return 0;
}
// True when the unit list is readable and no unit names the resource.
bool unitless(const discovery::Sampler& s,uint64_t resource,std::string& why){
    if(!census::Census::take(s,s.base).readable()){why="the actor manager's units are unreadable";return false;}
    if(const uint64_t u=unitOf(s,resource,nullptr)){why="catcher unit "+hex(u)+" already names the resource";return false;}
    return true;
}
// Registered scenes whose OriginalUUID (a prefab instance's source) or own ObjectUUID is the key.
std::vector<uint64_t> find(const discovery::Sampler& s,const Tree& t,const Uuid& key){
    std::vector<uint64_t> out;if(zero(key))return out;
    for(uint64_t p:t.all){uint64_t vt=0;Uuid original{},own{};
        if(!p||!rd(s,p,vt)||(vt!=s.base+SceneClass&&vt!=s.base+SceneResourceClass))continue;
        if((rd(s,p+SceneOriginal,original)&&original==key)||(rd(s,p+SceneUuid,own)&&own==key))out.push_back(p);}
    return out;
}
bool chain(const discovery::Sampler& s,uint64_t at,std::vector<Row>& rows,std::string& why){
    rows.clear();
    for(uint32_t depth=0;depth<MaxDepth;++depth){
        Row r;if(!row(s,at,r)){why="scene "+hex(at)+" is unreadable or not a Scene";return false;}
        for(const Row& seen:rows)if(seen.at==at){why="the scene's parents form a loop";return false;}
        rows.push_back(r);if(!r.parent)return true;at=r.parent;}
    why="more than "+std::to_string(MaxDepth)+" ancestors";return false;
}
std::string cstr(const discovery::Sampler& s,uint64_t at){
    std::string o;if(!at)return o;
    for(size_t i=0;i<200;++i){char c=0;if(!s.readOnce(at+i,&c,1)||!c)break;o+=c>=32&&c<127?c:'?';}
    return o;
}
struct Link {bool readable=false;uint64_t handle=0,entry=0,object=0,location=0;uint8_t flags=0;uint32_t links=0;Uuid target{};};
Link link(const discovery::Sampler& s,uint64_t ref){
    Link l;uint64_t word=0;if(!rd(s,ref,l.handle))return l;
    l.readable=true;if(!l.handle)return l;
    if(!rd(s,l.handle,l.entry)||!rd(s,l.handle+8,word)){l.readable=false;return l;}
    l.flags=uint8_t(word>>52);
    if(l.entry&&(!rd(s,l.entry,l.location)||!rd(s,l.entry+EntryUuid,l.target)||!rd(s,l.entry+EntryObject,l.object)||!rd(s,l.entry+EntryLinks,l.links)))l.readable=false;
    return l;
}
std::string describe(const discovery::Sampler& s,const Link& l){
    if(!l.readable)return "unreadable";
    if(!l.handle)return "no handle";
    if(!l.entry)return "handle "+hex(l.handle)+" without a link, flags "+hex(l.flags);
    return "handle "+hex(l.handle)+" entry "+hex(l.entry)+" flags "+hex(l.flags)+((l.flags&0x80)?" loaded":" not loaded")+" object "+hex(l.object)+
        " links "+std::to_string(l.links)+" Location \""+cstr(s,l.location)+"\" UUID "+text(l.target);
}
struct Territory {uint64_t at=0,scene=0,resource=0;uint32_t listed=0;Link body;};
Territory territory(const discovery::Sampler& s,const Uuid& key){
    Territory t;uint64_t C=0,array=0;int32_t n=0;
    if(!rd(s,s.base+game::DSCatcherManager::Slot,C)||!C||!rd(s,C+game::DSCatcherManager::TerritoryCount,n)||!rd(s,C+game::DSCatcherManager::Territories,array)||!array)return t;
    for(int32_t i=0;i<n&&i<4096;++i){uint64_t T=0;Uuid u{};
        if(!rd(s,array+8*uint64_t(i),T)||!T||!rd(s,T+8,u)||u!=key)continue;
        if(!t.listed++){t.at=T;rd(s,T+game::DSCatcherTerritoryLocator::Scene,t.scene);rd(s,T+game::DSCatcherTerritoryLocator::Resource,t.resource);if(t.resource)t.body=link(s,t.resource+game::BtUnitResource::Body);}}
    return t;
}
bool area(const discovery::Sampler& s,uint16_t& id){
    uint64_t A=0;uint8_t valid=0;
    return rd(s,s.base+AreaSlot,A)&&A&&rd(s,A+AreaValid,valid)&&valid&&rd(s,A+AreaId,id);
}
const char* typeName(int32_t t){static const char* n[]={"Normal","Large","OwnedByParent","Global"};return t>=0&&t<4?n[t]:"?";}
const char* dsName(uint8_t t){static const char* n[]={"Default","GlobalForMission","GlobalForFreeMission","GlobalForNormalScene","MissionScene","FreeMissionScene","NormalSceneForMissionSceneEvent"};return t<7?n[t]:"none";}
std::string line(const Row& r){
    std::ostringstream o;
    o<<"scene "<<hex(r.at)<<" UUID "<<text(r.uuid)<<" original "<<text(r.original)<<" at "<<num(r.position[0])<<" "<<num(r.position[1])<<" "<<num(r.position[2])
     <<" type "<<r.type<<" "<<typeName(r.type)<<" ds "<<dsName(r.dsType)<<" stream "<<unsigned(r.stream)<<" step "<<unsigned(r.step)<<" active "<<unsigned(r.active)
     <<" enabled "<<unsigned(r.enabled)<<" updates children "<<unsigned(r.open)<<" boost "<<unsigned(r.boost)<<" started "<<unsigned(r.started)<<" wanted "<<unsigned(r.wanted)<<" forced "<<unsigned(r.forced)
     <<" force facts "<<hex(r.facts[0])<<"/"<<hex(r.facts[1])<<"/"<<hex(r.facts[2])<<" read "<<unsigned(r.forces[0])<<"/"<<unsigned(r.forces[1])<<"/"<<unsigned(r.forces[2])
     <<" context "<<hex(r.context)<<" condition "<<hex(r.condition)<<" result "<<unsigned(r.conditionResult)<<" radius "<<num(r.radius)<<" encounter "<<num(r.encounter)
     <<" hint "<<num(r.hint)<<" children "<<r.children<<" autostart "<<unsigned(r.autoStart)<<" loading screen "<<unsigned(r.loadingScreen)<<" parent "<<hex(r.parent);
    return o.str();
}
std::string gateWhy(const Gate& g){
#ifndef MUTANT_ARENALOAD_LAB
    if(!g.lab)return "needs puppet_probe";
#endif
#ifndef MUTANT_ARENALOAD_THREAD
    if(!g.thread)return "not on the game thread";
#endif
#ifndef MUTANT_ARENALOAD_LOADED
    if(!g.loaded)return "world/room unavailable or loading";
#endif
    (void)g;return {};
}
// Everything arenaload checks before it writes. Read only.
struct Decision {Tree tree;std::vector<uint64_t> matches;std::vector<Row> rows;size_t large=0;bool useFact=false,useForce=false,missionScene=false,freeMission=false;
    std::optional<arenaplan::Plan> plan;std::string planWhy;};
std::optional<Decision> decide(const discovery::Sampler& s,Boss boss,uint32_t mode,const Gate& g,const Api& api,const State& state,std::string& why){
    Decision d;auto refuse=[&](const std::string& reason){why=reason;return std::nullopt;};
    if(mode>2)return refuse("mode is 0 (fact when it is the mission's scene, then the forced state), 1 (fact only) or 2 (forced state only)");
#ifndef MUTANT_ARENALOAD_ONCE
    if(state.active)return refuse("arenaload already asked for an arena: arenaunload first");
#else
    (void)state;
#endif
    if(!tree(s,d.tree,why))return std::nullopt;
#ifndef MUTANT_ARENALOAD_MANAGER
    if(d.tree.state==3)return refuse("the scene manager lets nothing load now (state 3)");
#endif
    const auto matches=find(s,d.tree,sceneUuid(boss));
    if(matches.empty())return refuse("the arena's scene "+text(sceneUuid(boss))+" is not registered in this world ("+std::to_string(d.tree.all.size())+" scenes, "+
        std::to_string(d.tree.roots.size())+" top-level): its file is not part of this world's scene tree");
#ifndef MUTANT_ARENALOAD_UNIQUE
    if(matches.size()!=1)return refuse(std::to_string(matches.size())+" registered scenes carry the arena's UUID");
#endif
    d.matches=matches;
    if(!chain(s,matches[0],d.rows,why))return std::nullopt;
    const Row& top=d.rows.back();
    if(top.type==3){
        if(d.rows.size()<2)return refuse("the arena's scene is a global root itself");
        if(std::find(d.tree.roots.begin(),d.tree.roots.end(),top.at)==d.tree.roots.end())return refuse("the arena's global ancestor "+hex(top.at)+" is not one of the manager's top-level scenes");
        d.large=d.rows.size()-2;
    }else d.large=d.rows.size()-1;
    const Row& L=d.rows[d.large];
#ifndef MUTANT_ARENALOAD_UNLOADED
    for(size_t i=0;i<=d.large;++i)if(d.rows[i].stream!=0||d.rows[i].active!=3)
        return refuse("scene "+hex(d.rows[i].at)+" is not unloaded (stream "+std::to_string(d.rows[i].stream)+", active "+std::to_string(d.rows[i].active)+"): arenaloaded reads a load in progress");
#endif
    // A scene with a parent is updated by the parent's update, and only while the parent says so (+0x299, set when
    // the parent's own load was asked, 0x241284e); unless it boosts its priority, its load also waits for that (0x240f8c0).
#ifndef MUTANT_ARENALOAD_PARENT
    if(d.large+1<d.rows.size()&&!d.rows[d.large+1].open)return refuse("the parent "+hex(d.rows[d.large+1].at)+" of the scene to load does not update its children (it is not loaded): nothing would read the request");
#endif
#ifndef MUTANT_ARENALOAD_FORCED
    if(L.forced!=0)return refuse("the scene to load already has forced state "+std::to_string(L.forced)+" (not the mod's)");
#endif
#ifndef MUTANT_ARENALOAD_LISTED
    if(territory(s,territoryUuid(boss)).listed)return refuse("the arena's territory is already listed here: catcherkeep and arenakeep 1 take it as it is");
#endif
    d.plan=arenaplan::read(s,boss,{g.lab,g.thread,g.loaded},api.lookup,d.planWhy);
    d.missionScene=d.plan&&d.plan->scene&&d.plan->activation
#ifndef MUTANT_ARENALOAD_MATCH
        &&d.plan->sceneKey==L.original
#endif
        ;
    d.freeMission=d.plan&&d.plan->klass==arenaplan::FreeClass;
    const std::string mission=d.plan?(d.plan->scene?"mission "+std::to_string(d.plan->id)+"'s large scene is "+text(d.plan->sceneKey)+(d.plan->activation?"":" without an activation fact"):"mission "+std::to_string(d.plan->id)+" names no scene"):"the mission plan was refused ("+d.planWhy+")";
    if(mode==1){
        if(!d.missionScene)return refuse("fact only, but the scene to load "+text(L.original)+" is not the mission's: "+mission);
        d.useFact=true;
    }else if(mode==2)d.useForce=true;
    else{
        d.useForce=true;d.useFact=d.missionScene;
        if(!d.useFact&&L.condition&&!L.conditionResult)return refuse("the scene to load "+text(L.original)+" has a streaming condition that reads false and no mission fact is known for it: "+mission);
    }
    // A mission's large scene rests with its unloading fact set; the export clears that one. Any other set
    // ForceUnloadFact on the way up keeps the scene unloaded whatever is asked.
#ifndef MUTANT_ARENALOAD_FORCEUNLOAD
    for(size_t i=0;i<d.rows.size();++i){const Row& r=d.rows[i];
        if(r.forces[0]&&!(i==d.large&&d.useFact&&d.plan->unloading&&r.facts[0]==d.plan->unloading))
            return refuse("scene "+hex(r.at)+" reads its ForceUnloadFact "+hex(r.facts[0])+" as set and arenaload would not clear it: the game keeps it unloaded");}
#endif
    if(d.useFact&&d.freeMission&&d.plan->area!=0xffff){
#ifndef MUTANT_ARENALOAD_AREA
        uint16_t here=0xffff;
        if(!area(s,here)||here!=d.plan->area)return refuse("the free mission's area "+std::to_string(d.plan->area)+" is not the current area ("+std::to_string(here)+"): the game's own export refuses it");
#endif
    }
    if(d.useForce&&(!api.force||!pinned(s,ForcePin)||!pinned(s,ReevaluatePin)))return refuse("Scene.SetForcedActivation 0x241dec0 / 0x241c790 differ from the pinned image, or no adapter");
    if(d.useFact&&(!api.activate||!pinned(s,d.freeMission?FreePin:LargePin)))return refuse(std::string("the mission scene export ")+(d.freeMission?"0x33c6e50":"0x33c7010")+" differs from the pinned image, or no adapter");
    return d;
}
// The scene arenaload asked for, found again: registered at the same address with the same OriginalUUID.
bool present(const discovery::Sampler& s,const State& state,Row& L){
    Tree t;std::string why;if(!tree(s,t,why))return false;
#ifndef MUTANT_ARENALOAD_SAME
    const auto again=find(s,t,state.largeUuid);
    if(std::find(again.begin(),again.end(),state.large)==again.end())return false;
#endif
    return row(s,state.large,L);
}
// The streaming manager, only when it is the pinned class with the three slots and prologues the mod calls and is not
// shutting down. 0 with the reason otherwise.
uint64_t streamManager(const discovery::Sampler& s,std::string& why){
    uint64_t M=0,vt=0,link=0,unlink=0,ask=0;uint8_t down=1;
    if(!rd(s,s.base+StreamSlot,M)||!M){why="no streaming manager";return 0;}
#ifndef MUTANT_ARENALOAD_STREAMCLASS
    if(!rd(s,M,vt)||vt!=s.base+StreamClass||!rd(s,vt+0x10,link)||link!=s.base+StreamLinkFn||!rd(s,vt+0x20,unlink)||unlink!=s.base+StreamUnlinkFn||
       !rd(s,vt+0x38,ask)||ask!=s.base+StreamAskFn){why="the streaming manager is not the pinned class with its link, unlink and request slots";return 0;}
#else
    (void)vt;(void)link;(void)unlink;(void)ask;
#endif
    if(!pinned(s,LinkPin)||!pinned(s,AskPin)||!pinned(s,RequestPin)||!pinned(s,ReleasePin)||!pinned(s,UnlinkPin)){
        why="the streaming manager's 0x1de3f30 / 0x1ddf0f0 / 0x1ddf180 / 0x1de6240 / 0x1de6930 differ from the pinned image";return 0;}
#ifndef MUTANT_ARENALOAD_STREAMDOWN
    if(!rd(s,M+StreamDown,down)||down){why="the streaming manager is shutting down (+0x99)";return 0;}
#else
    (void)down;
#endif
    return M;
}
// The engine's entry the mod linked still names the arena's Location and UUID. A load that dropped it (or gave its memory
// to something else) leaves the mod's handle pointing at another object: nothing may be asked of it then.
bool entryNames(const discovery::Sampler& s,uint64_t entry,const arenakinds::KindInfo& info){
    uint64_t location=0;Uuid target{};
#ifdef MUTANT_ARENALOAD_ENTRYGONE
    return true;
#endif
    return entry&&rd(s,entry,location)&&rd(s,entry+EntryUuid,target)&&target==info.objectsUuid&&cstr(s,location)==info.objectsLocation;
}
bool streamApi(const Api& a){return (a.storage||a.storageFor)&&a.link&&a.request&&a.unlink&&a.place&&a.poke&&a.list&&a.unlist;}
// The mod's reference as it reads now.
struct Mine {bool readable=false;uint64_t handle=0,entry=0,word=0,object=0;uint8_t flags=0;Uuid target{};};
Mine mine(const discovery::Sampler& s,uint64_t ref){
    Mine m;if(!ref||!rd(s,ref,m.handle)||!m.handle||!rd(s,m.handle,m.entry)||!rd(s,m.handle+8,m.word))return m;
    m.flags=uint8_t(m.word>>52);m.readable=true;
    if(m.entry&&(!rd(s,m.entry+EntryUuid,m.target)||!rd(s,m.entry+EntryObject,m.object)))m.readable=false;
    return m;
}
bool objects(const discovery::Sampler& s,uint64_t collection,std::vector<uint64_t>& out){
    int32_t n=0;uint64_t array=0;out.clear();
    if(!rd(s,collection+CollectionCount,n)||n<0||n>8192||!rd(s,collection+CollectionArray,array)||(n&&!array))return false;
    out.resize(size_t(n));return !n||s.readStrict(array,out.data(),8*size_t(n));
}
int index(const discovery::Sampler& s,uint64_t collection,uint64_t object){
    std::vector<uint64_t> all;if(!collection||!objects(s,collection,all))return -1;
    for(size_t i=0;i<all.size();++i)if(all[i]==object)return int(i);
    return -1;
}
// Where one of the arena's objects lives: which of a scene's collections lists it.
std::string where(const discovery::Sampler& s,uint64_t scene,uint64_t object){
    uint64_t own=0,fixed=0;rd(s,scene+0x80,own);rd(s,scene+0x140,fixed);const Link l=link(s,scene+SceneObjects);
    if(int i=index(s,own,object);i>=0)return "in the scene's collection (+0x80 "+hex(own)+", index "+std::to_string(i)+")";
    if(int i=index(s,fixed,object);i>=0)return "in the scene's non-streaming collection (+0x140 "+hex(fixed)+", index "+std::to_string(i)+")";
    if(int i=l.readable?index(s,l.object,object):-1;i>=0)return "in the linked objects collection ("+hex(l.object)+", index "+std::to_string(i)+")";
    return "in none of the scene's collections (+0x80 "+hex(own)+", +0x140 "+hex(fixed)+")";
}
// One line group per collection: each object's index, class (RVA), UUID and address.
void dump(const discovery::Sampler& s,std::ostream& out,const std::string& head,const std::string& what,uint64_t collection){
    std::vector<uint64_t> all;
    if(!collection){out<<head<<what<<": none\n";return;}
    if(!objects(s,collection,all)){out<<head<<what<<" "<<hex(collection)<<": unreadable\n";return;}
    out<<head<<what<<" "<<hex(collection)<<": "<<all.size()<<" objects";
    for(size_t i=0;i<all.size()&&i<256;++i){uint64_t c=0;Uuid u{};
        if(i%4==0)out<<"\n"<<head<<what;
        if(all[i]&&rd(s,all[i],c)&&rd(s,all[i]+8,u))out<<" ["<<i<<"] "<<hex(c-s.base)<<" "<<text(u)<<" "<<hex(all[i]);else out<<" ["<<i<<"] "<<hex(all[i])<<" unreadable";}
    out<<"\n";
}
// Where two objects of one class differ, qword by qword: a scene's instance against the file's template.
void differ(const discovery::Sampler& s,std::ostream& out,const std::string& head,uint64_t instance,uint64_t original,uint64_t size){
    unsigned shown=0;
    for(uint64_t at=0;at<size&&shown<72;at+=8){uint64_t a=0,b=0;const bool ra=rd(s,instance+at,a),rb=rd(s,original+at,b);
        if(ra&&rb&&a==b)continue;
        if(shown++%4==0)out<<"\n"<<head<<"instance/template";
        out<<" +"<<hex(at)<<" "<<(ra?hex(a):"?")<<"/"<<(rb?hex(b):"?");}
    out<<(shown?"\n":" none\n");
}
// Which loaded collections of the streaming manager list the objects: the file each came with, by Location and UUID.
void holders(const discovery::Sampler& s,std::ostream& out,const std::string& head,const std::vector<std::pair<uint64_t,std::string>>& wanted){
    uint64_t M=0,buckets=0;uint32_t size=0;
    if(!rd(s,s.base+StreamSlot,M)||!M||!rd(s,M+StreamMap,buckets)||!rd(s,M+StreamMapSize,size)||!buckets||size>(1u<<20)){out<<head<<"streaming map unreadable\n";return;}
    unsigned entries=0,collections=0,found=0;
    for(uint32_t b=0;b<size;++b){uint32_t hash=0;int32_t n=0;uint64_t list=0;const uint64_t bucket=buckets+uint64_t(b)*BucketSize;
        if(!s.readOnce(bucket,&hash,4)||!hash||!rd(s,bucket+BucketCount,n)||n<=0||n>4096||!rd(s,bucket+BucketEntries,list)||!list)continue;
        for(int32_t i=0;i<n;++i){uint64_t entry=0,object=0,vt=0,location=0;Uuid target{};
            if(!rd(s,list+8*uint64_t(i),entry)||!entry||!rd(s,entry+EntryObject,object))continue;
            ++entries;if(!object||!rd(s,object,vt))continue;
            std::vector<uint64_t> all;const bool collection=vt==s.base+CollectionClass&&objects(s,object,all);
            if(collection)++collections;
            for(const auto& w:wanted){int at=-2;
                if(object==w.first)at=-1;
                else if(collection)for(size_t k=0;k<all.size();++k)if(all[k]==w.first){at=int(k);break;}
                if(at==-2)continue;
                rd(s,entry,location);rd(s,entry+EntryUuid,target);++found;
                out<<head<<w.second<<" "<<hex(w.first)<<(at<0?" is the object of":" is object "+std::to_string(at)+" of collection "+hex(object)+" of")<<" entry "<<hex(entry)
                   <<" Location \""<<cstr(s,location)<<"\" UUID "<<text(target)<<"\n";}}}
    out<<head<<"streaming map: "<<size<<" buckets, "<<entries<<" entries, "<<collections<<" loaded collections read, "<<found<<" holder(s) found\n";
}
}
const char* objectsLocation(Boss b){return arenakinds::info(arenakinds::ofBoss(b)).objectsLocation;}
Uuid objectsUuid(Boss b){return arenakinds::info(arenakinds::ofBoss(b)).objectsUuid;}
Uuid sceneUuid(Boss b){return arenakinds::info(arenakinds::ofBoss(b)).sceneUuid;}
Uuid territoryUuid(Boss b){return arenakinds::info(arenakinds::ofBoss(b)).territoryUuid;}
uint8_t catcherType(Boss b){return arenakinds::info(arenakinds::ofBoss(b)).catcherType;}
uint8_t catcherType(Kind k){return arenakinds::info(k).catcherType;}
const char* kindName(Kind k){return arenakinds::info(k).name;}
std::optional<Command> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(w.size()<2)return std::nullopt;
#ifndef MUTANT_ARENALOAD_STAMP
    if(stamp.empty()||w.back()!=stamp)return std::nullopt;
#else
    (void)stamp;
#endif
    w.pop_back();Command c;
    auto bindKind=[&](const std::string& t)->bool{
        const auto k=arenakinds::findByName(t);if(!k)return false;
        const auto& info=arenakinds::info(*k);c.kind=*k;c.boss=info.planBoss;c.uuid=info.sceneUuid;return true;};
    if((w[0]=="arenaloaded"||w[0]=="arenaunload")&&w.size()<=2){
        c.verb=w[0]=="arenaloaded"?Verb::Loaded:Verb::Unload;
        if(w.size()==2&&!bindKind(w[1]))return std::nullopt;
        return c;}
    if(w[0]=="arenascene"&&w.size()==2){
        c.verb=Verb::Scene;
        if(bindKind(w[1]))return c;
        if(w[1].size()!=32||w[1].find_first_not_of("0123456789abcdef")!=std::string::npos)return std::nullopt;
        c.uuid=uuid(w[1].c_str());if(zero(c.uuid))return std::nullopt;
        return c;}
    if(w[0]=="arenaload"&&w.size()>=2&&w.size()<=5){
        if((w.size()==4&&w[2]=="template")||(w.size()==5&&!(w[2]=="template"&&w[3]=="pool")))return std::nullopt;
        c.verb=Verb::Load;if(!bindKind(w[1]))return std::nullopt;
        if(w.size()==3&&w[2]=="template"){c.templateRoute=true;return c;}
        if(w.size()==5&&w[2]=="template"&&w[3]=="pool"){
            if(w[4].empty()||w[4].size()>2||w[4].find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
            const uint32_t n=uint32_t(std::stoul(w[4]));if(n<1||n>PoolCeiling)return std::nullopt;
            c.templateRoute=true;c.pool=n;return c;}
        if(w.size()>=3){if(w[2]!="scene")return std::nullopt;c.sceneRoute=true;}
        if(w.size()==4){if(w[3]!="0"&&w[3]!="1"&&w[3]!="2")return std::nullopt;c.mode=uint32_t(w[3][0]-'0');}
        return c;}
    return std::nullopt;
}
bool scene(const discovery::Sampler& s,const Command& c,const Gate& g,const Api& api,const State& state,const Log& log){
    const auto ck=commandKind(c);
    const std::string head=std::string("ARENASCENE ")+(ck?kindName(*ck):text(c.uuid).c_str())+": ";
    if(auto why=gateWhy(g);!why.empty()){log(head+"refused: "+why+"\n");return false;}
    if(ck&&!c.boss&&zero(c.uuid)){
        const auto& info=kindInfo(api,*ck);
        log(head+"kind "+info.name+" (type "+std::to_string(info.catcherType)+"): "+
            (info.locationKnown?std::string("Location \"")+info.objectsLocation+"\" UUID "+text(info.objectsUuid)+" (no single replay scene UUID recorded)"
                               :arenakinds::refusal(info))+"\n");
        return true;}
    Tree t;std::string why;
    if(!tree(s,t,why)){log(head+"refused: "+why+"\n");return false;}
    std::ostringstream out;uint16_t here=0xffff;const bool areaKnown=area(s,here);
    out<<head<<"read only; scene manager "<<hex(t.manager)<<" state "<<t.state<<", "<<t.roots.size()<<" top-level scenes, "<<t.all.size()
       <<" registered scenes; current area "<<(areaKnown?std::to_string(here):"unknown")<<"\n";
    for(uint64_t r:t.roots){Row root;int32_t type=0;if(r&&rd(s,r+SceneType,type)&&type==3&&row(s,r,root))out<<head<<"global "<<line(root)<<"\n";}
    const auto matches=find(s,t,c.uuid);std::vector<uint64_t> onChain;
    out<<head<<matches.size()<<" registered scene(s) with UUID "<<text(c.uuid)<<(matches.empty()?": not part of this world's scene tree":"")<<"\n";
    for(uint64_t at:matches){
        std::vector<Row> rows;std::string bad;
        if(!chain(s,at,rows,bad))out<<head<<"chain of "<<hex(at)<<" stops: "<<bad<<"\n";
        for(size_t i=0;i<rows.size();++i){
            onChain.push_back(rows[i].at);
            out<<head<<"chain["<<i<<"] "<<line(rows[i])<<"\n";
            out<<head<<"chain["<<i<<"] objects: "<<describe(s,link(s,rows[i].at+SceneObjects))<<"\n";
            out<<head<<"chain["<<i<<"] graph: "<<describe(s,link(s,rows[i].at+SceneGraph))<<"; override graph: "<<describe(s,link(s,rows[i].at+SceneOverrideGraph))<<"\n";}
        // The scene's own children: each a scene with objects of its own.
        uint64_t kids=0;std::vector<uint64_t> list;
        if(!rows.empty()&&rows[0].children>0&&rows[0].children<=32&&rd(s,at+SceneChildCount+8,kids)&&kids){
            list.resize(size_t(rows[0].children));
            if(s.readStrict(kids,list.data(),8*list.size()))for(size_t i=0;i<list.size();++i){Row kid;
                if(!row(s,list[i],kid)){out<<head<<"child["<<i<<"] "<<hex(list[i])<<" unreadable or not a Scene\n";continue;}
                out<<head<<"child["<<i<<"] "<<line(kid)<<"\n"<<head<<"child["<<i<<"] objects: "<<describe(s,link(s,kid.at+SceneObjects))<<"\n";}}}
    if(c.boss){
        std::string planWhy;const auto plan=arenaplan::read(s,*c.boss,{g.lab,g.thread,g.loaded},api.lookup,planWhy);
        if(!plan)out<<head<<"mission plan refused: "<<planWhy<<"\n";
        else{
            out<<head<<"mission "<<plan->id<<" resource "<<hex(plan->resource)<<" class "<<hex(plan->klass)<<" UUID "<<text(plan->resourceKey)<<" area "<<plan->area
               <<", large scene "<<(plan->scene?text(plan->sceneKey):"absent")<<", activation fact "<<(plan->activation?hex(plan->activation)+" UUID "+text(plan->activationKey):"absent")
               <<", unloading fact "<<(plan->unloading?hex(plan->unloading)+" UUID "+text(plan->unloadingKey):"absent")<<"\n";
            if(plan->scene){
                const auto large=find(s,t,plan->sceneKey);
                out<<head<<"the mission's large scene is registered "<<large.size()<<" time(s)";
                bool above=false;for(uint64_t at:large)above=above||std::find(onChain.begin(),onChain.end(),at)!=onChain.end();
                out<<"; it is "<<(above?"":"NOT ")<<"the arena's scene or one of its ancestors\n";
                for(uint64_t at:large){Row r;if(row(s,at,r))out<<head<<"mission scene "<<line(r)<<"\n";}}}
        const Territory T=territory(s,territoryUuid(*c.boss));
        out<<head<<"territory "<<text(territoryUuid(*c.boss))<<" listed "<<T.listed<<" time(s)";
        if(T.listed)out<<": "<<hex(T.at)<<" scene record "<<hex(T.scene)<<" resource "<<hex(T.resource)<<" body data: "<<describe(s,T.body);
        out<<"\n";
        for(uint64_t at:matches){
            uint64_t own=0,fixed=0;rd(s,at+0x80,own);rd(s,at+0x140,fixed);const Link file=link(s,at+SceneObjects);
            // What the scene made of its objects file: its instance collection beside the file's own list.
            dump(s,out,head,"instance",own);dump(s,out,head,"file",file.readable?file.object:0);if(fixed)dump(s,out,head,"non-streaming",fixed);
            std::vector<std::pair<uint64_t,std::string>> wanted{{at,"the arena's scene"}};
            if(T.listed){
                out<<head<<"the territory is "<<where(s,at,T.at)<<"\n";
                if(T.resource){out<<head<<"its unit resource is "<<where(s,at,T.resource)<<"\n";wanted.push_back({T.resource,"the unit resource"});}
                std::vector<uint64_t> source;const int i=index(s,own,T.at);uint64_t a=0,b=0;
                if(i>=0&&file.readable&&objects(s,file.object,source)&&size_t(i)<source.size()&&rd(s,T.at,a)&&rd(s,source[size_t(i)],b)&&a==b){
                    out<<head<<"territory instance "<<hex(T.at)<<" against the file's object "<<i<<" "<<hex(source[size_t(i)])<<" (same class), differing qwords of 0x200:";
                    differ(s,out,head,T.at,source[size_t(i)],0x200);}
                else out<<head<<"the file has no object of the territory's class at its index "<<i<<"\n";}
            holders(s,out,head,wanted);}
        if(state.stream){const Mine own=mine(s,state.ref);if(own.readable&&own.object)dump(s,out,head,"the mod's file",own.object);}
        {const Mine m=state.stream?mine(s,state.ref):Mine{};
         if(state.stream)out<<head<<"the mod's own reference: "<<describe(s,link(s,state.ref))<<(m.readable?"":" (unreadable)")<<"\n";}
        std::string verdict;const auto d=decide(s,*c.boss,0,g,api,state,verdict);
        if(d)out<<head<<"arenaload scene would ask for scene "<<hex(d->rows[d->large].at)<<" original "<<text(d->rows[d->large].original)<<" ("<<(d->large?"an ancestor of the arena's scene":"the arena's scene itself")
                <<"): "<<(d->useFact?"the mission's activation fact, then ":"")<<"the forced state; nothing written by this command\n";
        else out<<head<<"arenaload scene would refuse: "<<verdict<<"\n";}
    log(out.str());return true;
}
static bool loadScene(const discovery::Sampler& s,const Command& c,const Gate& g,const Api& api,State& state,const Log& log){
    if(c.verb!=Verb::Load||!c.boss)return false;
    const Boss boss=*c.boss;const std::string head=std::string("ARENALOAD ")+name(boss)+": ";
    auto refuse=[&](const std::string& why){log(head+"refused: "+why+"; nothing written\n");return false;};
    if(auto why=gateWhy(g);!why.empty())return refuse(why);
    std::string why;const auto d=decide(s,boss,c.mode,g,api,state,why);
    if(!d)return refuse(why);
    const Row& L=d->rows[d->large];
#ifndef MUTANT_ARENALOAD_SNAPSHOT
    {Tree again;Row now;std::string bad;
     if(!tree(s,again,bad)||again.manager!=d->tree.manager||again.state!=d->tree.state||find(s,again,sceneUuid(boss))!=d->matches||
        !row(s,L.at,now)||now.original!=L.original||now.stream!=L.stream||now.active!=L.active||now.forced!=L.forced||now.parent!=L.parent)
         return refuse("the scene tree changed during the checks; retry when settled");}
#endif
    std::ostringstream out;
    out<<head<<"scene to load "<<line(L)<<"\n";
    State next;next.active=true;next.boss=boss;next.kind=arenakinds::ofBoss(boss);next.large=L.at;next.largeUuid=L.original;next.freeMission=d->freeMission;
    if(d->useFact){
        next.resourceUuid=d->plan->resourceKey;next.factSet=true;
        api.activate(d->plan->resourceKey,true,d->freeMission);
        out<<head<<"asked "<<(d->freeMission?"ActivateFreeMissionScene 0x33c6e50":"ActivateMissionLargeScene 0x33c7010")<<"(resource UUID "<<text(d->plan->resourceKey)
           <<", 1): activation fact "<<hex(d->plan->activation)<<" UUID "<<text(d->plan->activationKey)<<" in the mission scene context\n";}
    if(d->useForce){
        next.forced=true;api.force(L.at,1);
        uint8_t now=0xff;rd(s,L.at+SceneForced,now);
        out<<head<<"asked Scene.SetForcedActivation 0x241dec0(scene "<<hex(L.at)<<", ForcedActive): forced state reads "<<unsigned(now)<<"\n";}
    if(!L.parent)out<<head<<"note: a top-level scene; the manager updates it only while the player is inside its hint radius ("<<num(std::max(L.hint,L.radius))<<" m) of its place\n";
    out<<head<<"asked; the game streams it by its own update. Poll arenaloaded; arenaunload gives it back\n";
    state=next;log(out.str());return true;
}
static Progress loadedScene(const discovery::Sampler& s,const Gate& g,const State& state,const Log& log){
    const std::string head=std::string("ARENALOAD ")+(state.active?name(state.boss):"none")+": ";
    auto refuse=[&](const std::string& why){log(head+"arenaloaded refused: "+why+"\n");return Progress::Refused;};
    if(auto why=gateWhy(g);!why.empty())return refuse(why);
    if(!state.active)return refuse("arenaload asked for nothing");
    Row L;
    if(!present(s,state,L))return refuse("the scene arenaload asked for ("+hex(state.large)+", "+text(state.largeUuid)+") is no longer registered: arenaunload clears the receipt");
    Tree t;std::string bad;tree(s,t,bad);
    const auto arena=find(s,t,sceneUuid(state.boss));Row A;const bool arenaRead=arena.size()==1&&row(s,arena[0],A);
    const Territory T=territory(s,territoryUuid(state.boss));
    std::ostringstream out;std::vector<std::string> missing;
    out<<head<<"scene "<<hex(L.at)<<" stream "<<unsigned(L.stream)<<" step "<<unsigned(L.step)<<" active "<<unsigned(L.active)<<" condition "<<hex(L.condition)<<" result "<<unsigned(L.conditionResult)
       <<" forced "<<unsigned(L.forced)<<" force unload "<<unsigned(L.forces[0])<<" children "<<L.children<<"; arena scene "<<(arenaRead?hex(A.at)+" stream "+std::to_string(A.stream)+" active "+std::to_string(A.active):std::to_string(arena.size())+" registered")
       <<"; territory listed "<<T.listed<<" scene record "<<hex(T.scene)<<" resource "<<hex(T.resource)<<" body data "<<describe(s,T.body)<<"\n";
    if(L.stream!=2)missing.push_back(std::string("the scene is not loaded (stream ")+std::to_string(L.stream)+(L.stream?": loading":": unloaded")+
        (L.condition&&!L.conditionResult?", its streaming condition reads false":"")+(L.forces[0]?", its ForceUnloadFact reads set":"")+(state.forced&&L.forced!=1?", its forced state is no longer ForcedActive":"")+")");
    if(arenaRead&&A.at!=L.at&&A.stream!=2)missing.push_back("the arena's own scene is not loaded (stream "+std::to_string(A.stream)+")");
    if(!T.listed)missing.push_back("the territory is not listed by the catcher manager");
    else{
        if(!T.scene)missing.push_back("the territory has no scene record");
        if(!T.resource)missing.push_back("the territory names no unit resource");
        else if(!T.body.readable||!T.body.entry||!(T.body.flags&0x80)||!T.body.object)missing.push_back("the unit resource's body data is not loaded");}
#ifdef MUTANT_ARENALOAD_COMPLETE
    missing.clear();
#endif
    if(!missing.empty()){
        out<<head<<"waiting:";for(size_t i=0;i<missing.size();++i)out<<(i?"; ":" ")<<missing[i];
        out<<"\n";log(out.str());return Progress::Waiting;}
    out<<head<<"loaded: scene, territory "<<hex(T.at)<<", scene record, unit resource and body data present"<<(state.held?" (holds were asked before)":"")<<"\n";
    log(out.str());return Progress::Complete;
}
static bool unloadScene(const discovery::Sampler& s,const Gate& g,const Api& api,State& state,const Log& log){
    const std::string head=std::string("ARENALOAD ")+(state.active?name(state.boss):"none")+": ";
    auto refuse=[&](const std::string& why){log(head+"arenaunload refused: "+why+"; nothing written\n");return false;};
    if(auto why=gateWhy(g);!why.empty())return refuse(why);
    if(!state.active)return refuse("arenaload asked for nothing");
#ifndef MUTANT_ARENALOAD_BUSY
    if(g.farFight)return refuse("a far fight borrows a territory: catcherat_end and catcherfar_drop first");
#endif
    if(state.forced&&(!api.force||!pinned(s,ForcePin)||!pinned(s,ReevaluatePin)))return refuse("Scene.SetForcedActivation 0x241dec0 / 0x241c790 differ from the pinned image, or no adapter");
    if(state.factSet&&(!api.activate||!pinned(s,state.freeMission?FreePin:LargePin)))return refuse("the mission scene export differs from the pinned image, or no adapter");
    std::ostringstream out;Row L;
    if(state.forced){
        if(!present(s,state,L))out<<head<<"the scene "<<hex(state.large)<<" is no longer registered: its forced state went with it, not written\n";
#ifndef MUTANT_ARENALOAD_FOREIGN
        else if(L.forced!=1)out<<head<<"the scene's forced state reads "<<unsigned(L.forced)<<", not the ForcedActive arenaload set: left alone\n";
#endif
        else{api.force(state.large,0);uint8_t now=0xff;rd(s,state.large+SceneForced,now);
            out<<head<<"asked Scene.SetForcedActivation 0x241dec0(scene "<<hex(state.large)<<", NoForcedState): forced state reads "<<unsigned(now)<<"\n";}}
#ifndef MUTANT_ARENALOAD_UNDO
    if(state.factSet)
#endif
    {api.activate(state.resourceUuid,false,state.freeMission);
     out<<head<<"asked "<<(state.freeMission?"ActivateFreeMissionScene 0x33c6e50":"ActivateMissionLargeScene 0x33c7010")<<"(resource UUID "<<text(state.resourceUuid)<<", 0)\n";}
    out<<head<<"given back; the game unloads the scene by its own update (catcherkept reads what the holds kept)\n";
    state=State{};log(out.str());return true;
}
// ---- By Location: the mod's own streaming reference ----
static bool loadStream(const discovery::Sampler& s,Kind kind,bool templated,uint32_t pool,const Gate& g,const Api& api,State& state,const Log& log){
    const auto& info=kindInfo(api,kind);
    const std::string head=std::string("ARENALOAD ")+info.name+": ";
    auto refuse=[&](const std::string& why){log(head+"refused: "+why+"; nothing written\n");return false;};
    if(auto why=gateWhy(g);!why.empty())return refuse(why);
    if(auto no=arenakinds::refusal(info);!no.empty())return refuse(no);
#ifndef MUTANT_ARENALOAD_POOL_LIMIT
    if(pool>std::min(g.poolLimit,PoolCeiling))return refuse("pool "+std::to_string(pool)+" is above "+std::to_string(std::min(g.poolLimit,PoolCeiling))
                                                        +" (the lab's keyed-fight limit raises it: multiboss cap N)");
#endif
#ifndef MUTANT_ARENALOAD_STREAMONCE
    if(state.active)return refuse("arenaload already asked for an arena: arenaunload first");
#endif
    std::string why;const uint64_t M=streamManager(s,why);
    if(!M)return refuse(why);
    Tree t;if(!tree(s,t,why))return refuse(why);
#ifndef MUTANT_ARENALOAD_REGISTERED
    if(!zero(info.sceneUuid)&&!find(s,t,info.sceneUuid).empty())return refuse(std::string("this world registers the arena's scene: its own load is `arenaload ")+info.name+" scene`");
#endif
    uint64_t C=0;
    if(!rd(s,s.base+game::DSCatcherManager::Slot,C)||!C)return refuse("no catcher manager (not in the world)");
#ifndef MUTANT_ARENALOAD_STREAMLISTED
    if(!zero(info.territoryUuid)&&territory(s,info.territoryUuid).listed)return refuse("the arena's territory is already listed here: catcherkeep takes it as it is");
#endif
    if(!streamApi(api))return refuse("no streaming adapter");
    const Storage st=storageOf(api,info);const Mine m=mine(s,st.ref);uint64_t words=0;uint8_t active=1;
    if(!st.ref||!st.location||!st.record||!m.readable||!rd(s,st.location,words)||cstr(s,words)!=info.objectsLocation||!rd(s,st.record+SceneActive,active)||active)
        return refuse("the mod's reference, Location or scene record is not prepared");
#ifndef MUTANT_ARENALOAD_CLEAN
    if(m.entry||m.flags)return refuse("the mod's reference is linked already (entry "+hex(m.entry)+", flags "+hex(m.flags)+"): arenaunload first");
#endif
    api.link(st.ref,st.location,info.objectsUuid);
    const Mine linked=mine(s,st.ref);
#ifndef MUTANT_ARENALOAD_LINKED
    if(!linked.readable||!linked.entry||linked.target!=info.objectsUuid||(linked.word&0xfffffffffffffull)!=M){
        if(linked.readable&&linked.entry)api.unlink(st.ref);
        log(head+"refused: the link did not give an entry for the Location and UUID (entry "+hex(linked.entry)+"); unlinked again, nothing requested\n");return false;}
#endif
    api.request(st.ref,StreamLevel);
    State next;next.active=true;next.stream=true;next.kind=kind;if(info.planBoss)next.boss=*info.planBoss;
    next.manager=M;next.ref=st.ref;next.entry=linked.entry;next.record=st.record;next.templated=templated;next.pool=pool;
    state=next;
    log(head+"linked the mod's reference to Location \""+info.objectsLocation+"\" UUID "+text(info.objectsUuid)+" (0x1de3f30): "+describe(s,link(s,st.ref))+"\n"+
        head+"requested it (0x1ddf0f0, level "+std::to_string(StreamLevel)+"); the game streams it. Poll arenaloaded; arenaunload gives it back\n");
    return true;
}
static Progress loadedStream(const discovery::Sampler& s,const Gate&,const Api& api,State& state,const Log& log){
    const auto& info=kindInfo(api,state.kind);
    const std::string head=std::string("ARENALOAD ")+info.name+": ";
    auto refuse=[&](const std::string& why){log(head+"arenaloaded refused: "+why+"\n");return Progress::Refused;};
    auto wait=[&](const std::string& why){log(head+"waiting: "+why+"\n");return Progress::Waiting;};
    std::string why;const uint64_t M=streamManager(s,why);const Mine m=mine(s,state.ref);
    if(!M)return refuse(why);
#ifndef MUTANT_ARENALOAD_STALE
    if(M!=state.manager||!m.readable||m.entry!=state.entry||(m.word&0xfffffffffffffull)!=M)
        return refuse("the streaming manager or the mod's link changed since arenaload: arenaunload clears the receipt and calls nothing");
#endif
    if(!entryNames(s,state.entry,info))return refuse("the streaming entry "+hex(state.entry)+" no longer names the arena's Location and UUID (a load dropped it?): arenaunload clears the receipt and calls nothing");
    if(!(m.flags&0x80)||!m.object)return wait("the collection is streaming (reference flags "+hex(m.flags)+", no object yet)");
    uint64_t vt=0;std::vector<uint64_t> all;
#ifndef MUTANT_ARENALOAD_COLLECTION
    if(!rd(s,m.object,vt)||vt!=s.base+CollectionClass)return refuse("the loaded object "+hex(m.object)+" is not an ObjectCollection (class "+hex(vt-s.base)+")");
#else
    (void)vt;
#endif
    if(!objects(s,m.object,all))return refuse("the collection's object list is unreadable");
    uint64_t T=0;Uuid key=info.territoryUuid;
    if(!zero(key))for(uint64_t o:all){Uuid u{};if(o&&rd(s,o+8,u)&&u==key){T=o;break;}}
    if(!T){
        // No instance in a file: its territory objects are templates (the class the catcher manager lists).
        std::vector<size_t> templates;std::ostringstream found;
        for(size_t i=0;i<all.size();++i){
            if(!all[i]||!arenakinds::isTerritory(s,all[i]))continue;
            Uuid u{};uint64_t resource=0;std::array<double,3> at{};rd(s,all[i]+8,u);rd(s,all[i]+game::DSCatcherTerritoryLocator::Resource,resource);rd(s,all[i]+game::DSCatcherTerritoryLocator::Centre,at);
            templates.push_back(i);found<<" index "<<i<<" "<<hex(all[i])<<" UUID "<<text(u)<<" unit resource "<<hex(resource)<<" at "<<num(at[0])<<" "<<num(at[1])<<" "<<num(at[2])<<";";}
        std::ostringstream classes;size_t shown=0;
        for(uint64_t o:all){uint64_t c=0;if(shown++<48&&o&&rd(s,o,c))classes<<" "<<hex(c-s.base);}
#ifndef MUTANT_ARENALOAD_TEMPLATE
        if(!state.templated)return refuse("the collection "+hex(m.object)+" ("+std::to_string(all.size())+" objects) holds no object with the territory UUID "+text(key)+
            " (a scene's instance); DSCatcherTerritoryLocator templates:"+(templates.empty()?" none;":found.str())+" classes:"+classes.str()+"; `arenaload "+info.name+
            " template` takes a single template; arenaunload gives the request back");
#endif
#ifndef MUTANT_ARENALOAD_TEMPLATEONE
        if(templates.size()!=1)return refuse("the collection "+hex(m.object)+" holds "+std::to_string(templates.size())+" DSCatcherTerritoryLocator templates, not one:"+found.str()+" classes:"+classes.str());
#else
        if(templates.empty())return refuse("no template");
#endif
        T=all[templates[0]];
        if(!rd(s,T+8,key)||zero(key))return refuse("the template's UUID is unreadable");
        if(!state.listed)log(head+"taking the file's own territory object (a template, not a scene's instance):"+found.str()+"\n");}
    uint64_t R=0,record=0;
    if(!rd(s,T+game::DSCatcherTerritoryLocator::Resource,R)||!R||!rd(s,T+game::DSCatcherTerritoryLocator::Scene,record))return refuse("territory "+hex(T)+" names no unit resource, or is unreadable");
    Territory now=territory(s,key);
#ifndef MUTANT_ARENALOAD_TWIN
    if(now.listed&&now.at!=T)return refuse("this world lists another territory "+hex(now.at)+" with that UUID: never two of one");
#endif
    if(!now.listed&&!state.listed){
        uint64_t C=0;std::array<double,3> centre{};float radius=0;
        if(!rd(s,s.base+game::DSCatcherManager::Slot,C)||!C)return wait("no catcher manager now (a load): the territory is listed when the world is back");
        if(!streamApi(api)||!rd(s,T+game::DSCatcherTerritoryLocator::Centre,centre)||!rd(s,T+game::DSCatcherTerritoryLocator::Radius,radius))return refuse("no adapter, or the territory's place is unreadable");
        if(state.pool&&!state.poolSet){
            // pool N: R+0x20 before the territory is listed, so the unit the listing makes has N actors (0x22f7110 reads
            // it once, at 0x22f713a). Only for this file's resource, of the boss's type, while no unit names it.
            uint32_t before=0,after=0;uint8_t type=0xff;std::string busy;
            if(!rd(s,R+game::BtUnitResource::Pool,before)||!rd(s,R+game::BtUnitResource::CatcherType,type))return refuse("the unit resource "+hex(R)+"'s pool (R+0x20) or type is unreadable; nothing written");
            if(type!=info.catcherType)return refuse("the unit resource "+hex(R)+" is of catcher type "+std::to_string(type)+", not the "+info.name+"'s; nothing written");
            if(before<1||before>PoolCeiling)return refuse("the unit resource's pool reads "+std::to_string(before)+" (1.."+std::to_string(PoolCeiling)+" expected); nothing written");
#ifndef MUTANT_ARENALOAD_POOL_UNIT
            if(!unitless(s,R,busy))return refuse(busy+": its pool was read when it was made; nothing written");
#endif
            if(!api.poke32)return refuse("no adapter for the pool");
            api.poke32(R+game::BtUnitResource::Pool,state.pool);
            const bool read=rd(s,R+game::BtUnitResource::Pool,after);
#ifndef MUTANT_ARENALOAD_POOL_VERIFY
            if(!read||after!=state.pool){api.poke32(R+game::BtUnitResource::Pool,before);return refuse("the pool R+0x20 reads "+(read?std::to_string(after):std::string("unreadable"))+" after writing "+std::to_string(state.pool)+": written back to "+std::to_string(before)+", not listed");}
#endif
            // R+0x24 (MaxEntityCount): the unit's entity slots (0x2a00260 sizes unit+0x250 from it when the unit is made);
            // an actor without a slot never gets an entity (0x2a85f30): the pool alone makes a second boss that never acts.
            uint32_t entities=0,entitiesAfter=0;
            if(!rd(s,R+game::BtUnitResource::Entities,entities)||entities>PoolCeiling){api.poke32(R+game::BtUnitResource::Pool,before);
                return refuse("the unit resource's entity count R+0x24 is unreadable or above "+std::to_string(PoolCeiling)+": the pool written back to "+std::to_string(before)+", not listed");}
            bool raised=false;
#ifndef MUTANT_ARENALOAD_POOL_ENTITIES
            if(entities<state.pool){
                api.poke32(R+game::BtUnitResource::Entities,state.pool);raised=true;
                const bool back=rd(s,R+game::BtUnitResource::Entities,entitiesAfter);
                if(!back||entitiesAfter!=state.pool){api.poke32(R+game::BtUnitResource::Entities,entities);api.poke32(R+game::BtUnitResource::Pool,before);
                    return refuse("the entity count R+0x24 reads "+(back?std::to_string(entitiesAfter):std::string("unreadable"))+" after writing "+std::to_string(state.pool)
                                  +": both written back ("+std::to_string(before)+", "+std::to_string(entities)+"), not listed");}}
#endif
            state.poolSet=true;state.poolOriginal=before;state.poolResource=R;state.entitiesSet=raised;state.entitiesOriginal=entities;
            log(head+"unit resource "+hex(R)+" pool (R+0x20) "+std::to_string(before)+" -> "+std::to_string(after)+" (read back) before the listing"
                +(raised?", entity slots (R+0x24 MaxEntityCount) "+std::to_string(entities)+" -> "+std::to_string(entitiesAfter)+" (read back)"
                        :", entity slots (R+0x24) "+std::to_string(entities)+" already enough")
                +"; arenaunload writes the original"+(raised?"s":"")+" back\n");}
        std::ostringstream out;
        out<<head<<"collection "<<hex(m.object)<<" loaded with "<<all.size()<<" objects; territory "<<hex(T)<<" at "<<num(centre[0])<<" "<<num(centre[1])<<" "<<num(centre[2])
           <<" radius "<<num(radius)<<", unit resource "<<hex(R)<<", scene record "<<hex(record)<<"\n";
#ifndef MUTANT_ARENALOAD_RECORD
        if(!record)
#endif
        {api.place(state.record,centre,radius);api.poke(T+game::DSCatcherTerritoryLocator::Scene,state.record);state.recordSet=true;
         out<<head<<"scene record (T+0x1e0) set to the mod's record "<<hex(state.record)<<" (its +0x2e8 is 0: the catcher manager's scene message 0x2415bf0 returns at once)\n";}
        state.territory=T;state.territoryKey=key;state.listed=true;
        api.list(T);
        out<<head<<"listed the game's way (0x2a1cc50): listed "<<territory(s,key).listed<<"\n";
        if(state.poolSet){uint32_t pool=0;int32_t slots=-1;const uint64_t unit=unitOf(s,R,&pool);if(unit)rd(s,unit+UnitEntitySlots,slots);
            out<<head<<"its catcher unit "<<hex(unit)<<" has a pool of "<<pool<<" and "<<slots<<" entity slot(s) (asked "<<state.pool<<")\n";}
        log(out.str());now=territory(s,key);}
    state.territory=T;
    if(!now.listed)return wait("the territory is not listed by the catcher manager (a world change since it was listed: arenaunload, then arenaload again)");
    if(!now.scene)return wait("the territory has no scene record");
    if(!now.body.readable||!now.body.entry||!(now.body.flags&0x80)||!now.body.object)
        return wait("the unit resource's body data is not loaded yet: "+describe(s,now.body));
    log(head+"loaded: collection "+hex(m.object)+", territory "+hex(T)+" listed, scene record "+hex(now.scene)+", unit resource "+hex(now.resource)+", body data "+hex(now.body.object)+(state.held?" (catcherkeep was asked before)":"")+"\n");
    return Progress::Complete;
}
static bool unloadStream(const discovery::Sampler& s,const Gate& g,const Api& api,State& state,const Log& log){
    const auto& info=kindInfo(api,state.kind);
    const std::string head=std::string("ARENALOAD ")+info.name+": ";
    auto refuse=[&](const std::string& why){log(head+"arenaunload refused: "+why+"; nothing written\n");return false;};
#ifndef MUTANT_ARENALOAD_STREAMBUSY
    if(g.farFight)return refuse("a far fight borrows a territory: catcherat_end and catcherfar_drop first");
#endif
#ifndef MUTANT_ARENALOAD_KEPT
    if(state.territory&&g.kept&&g.kept(state.territory))return refuse("catcherkeep still holds the territory: catcherfar_drop 1 first");
#endif
#ifndef MUTANT_ARENALOAD_FIRST
    // The research's rule 3: C+0xc0 is the first catcher fight's parameter until the manager removed every record; the
    // rubble update reads it. The boss data it names stays loaded until then.
    if(state.territory&&g.first)if(auto no=g.first(state.territory);!no.empty())return refuse(no);
#endif
    uint64_t now=0;rd(s,s.base+StreamSlot,now);const Mine m=mine(s,state.ref);
#ifndef MUTANT_ARENALOAD_STALEUNLOAD
    if(now!=state.manager||!m.readable||m.entry!=state.entry){
        log(head+"the streaming manager or the mod's link changed since arenaload (manager "+hex(now)+", entry "+hex(m.entry)+"): receipt cleared, nothing called\n");
        state=State{};return true;}
#endif
    if(!entryNames(s,state.entry,info)){
        log(head+"the streaming entry "+hex(state.entry)+" no longer names the arena's Location and UUID (a load dropped it?): receipt cleared, nothing called; "
            "the mod's handle stays as it is, so a new arenaload is refused until the game restarts\n");
        state=State{};return true;}
    std::string why;
    if(!streamManager(s,why))return refuse(why);
    if(!streamApi(api))return refuse("no streaming adapter");
    std::ostringstream out;
    if(state.listed){
        const Territory T=territory(s,state.territoryKey);
        if(T.listed&&T.at==state.territory){api.unlist(state.territory);out<<head<<"territory "<<hex(state.territory)<<" unlisted (0x2a270c0): listed "<<territory(s,state.territoryKey).listed<<"\n";}
        else out<<head<<"the territory is no longer listed by this world's catcher manager: not unlisted\n";}
    if(state.poolSet){
        // The pool back once the unit is gone with the listing (a unit made later takes the original again).
        uint32_t now=0;const uint64_t unit=unitOf(s,state.poolResource,nullptr);
        if(rd(s,state.poolResource+game::BtUnitResource::Pool,now)&&now==state.pool){
#ifndef MUTANT_ARENALOAD_POOL_RESTORE
            api.poke32(state.poolResource+game::BtUnitResource::Pool,state.poolOriginal);
#endif
            uint32_t back=0;const bool read=rd(s,state.poolResource+game::BtUnitResource::Pool,back);
            out<<head<<"unit resource "<<hex(state.poolResource)<<" pool (R+0x20) "<<now<<" -> "<<(read?std::to_string(back):std::string("unreadable"))<<(read&&back==state.poolOriginal?" (restored)":" (NOT RESTORED)")
               <<(unit?", a unit still names it: "+hex(unit):std::string(", no unit names it"))<<"\n";}
        else out<<head<<"the pool R+0x20 no longer reads "<<state.pool<<" ("<<now<<"): left alone\n";
        if(state.entitiesSet){uint32_t e=0;
            if(rd(s,state.poolResource+game::BtUnitResource::Entities,e)&&e==state.pool){
#ifndef MUTANT_ARENALOAD_POOL_RESTORE
                api.poke32(state.poolResource+game::BtUnitResource::Entities,state.entitiesOriginal);
#endif
                uint32_t back=0;const bool read=rd(s,state.poolResource+game::BtUnitResource::Entities,back);
                out<<head<<"unit resource "<<hex(state.poolResource)<<" entity slots (R+0x24) "<<e<<" -> "<<(read?std::to_string(back):std::string("unreadable"))
                   <<(read&&back==state.entitiesOriginal?" (restored)":" (NOT RESTORED)")<<"\n";}
            else out<<head<<"the entity count R+0x24 no longer reads "<<state.pool<<" ("<<e<<"): left alone\n";}}
    if(state.recordSet){uint64_t record=0;
#ifndef MUTANT_ARENALOAD_STREAMFOREIGN
        if(!rd(s,state.territory+game::DSCatcherTerritoryLocator::Scene,record)||record!=state.record)out<<head<<"the territory's scene record reads "<<hex(record)<<", not the mod's: left alone\n";
        else
#endif
        {api.poke(state.territory+game::DSCatcherTerritoryLocator::Scene,0);out<<head<<"scene record (T+0x1e0) back to null\n";}}
    api.request(state.ref,0);api.unlink(state.ref);
    const Mine after=mine(s,state.ref);
    out<<head<<"request released (0x1ddf0f0, level 0) and reference unlinked (0x1de6930): entry "<<hex(after.entry)<<" flags "<<hex(after.flags)<<"\n";
    state=State{};log(out.str());return true;
}
bool load(const discovery::Sampler& s,const Command& c,const Gate& g,const Api& api,State& state,const Log& log){
    const auto kind=commandKind(c);
    if(c.verb!=Verb::Load||!kind)return false;
    if(c.sceneRoute){
        if(!c.boss){log(std::string("ARENALOAD ")+kindName(*kind)+": refused: the scene route is only for mission-plan bosses (titan, whale); use `arenaload "+kindName(*kind)+" template`; nothing written\n");return false;}
        return loadScene(s,c,g,api,state,log);}
    return loadStream(s,*kind,c.templateRoute,c.pool,g,api,state,log);
}
Progress loaded(const discovery::Sampler& s,const Gate& g,const Api& api,State& state,const Log& log){
    if(!state.active||!state.stream)return loadedScene(s,g,state,log);
    if(auto why=gateWhy(g);!why.empty()){log(std::string("ARENALOAD ")+kindName(state.kind)+": arenaloaded refused: "+why+"\n");return Progress::Refused;}
    return loadedStream(s,g,api,state,log);
}
bool unload(const discovery::Sampler& s,const Gate& g,const Api& api,State& state,const Log& log){
    if(!state.active||!state.stream)return unloadScene(s,g,api,state,log);
    if(auto why=gateWhy(g);!why.empty()){log(std::string("ARENALOAD ")+kindName(state.kind)+": arenaunload refused: "+why+"; nothing written\n");return false;}
    return unloadStream(s,g,api,state,log);
}
Api native(mod::ImageBase base){
    Api api;api.lookup=arenaplan::native(base);
#ifdef _WIN32
    api.force=[base](uint64_t scene,uint8_t state){reinterpret_cast<void(*)(uint64_t,uint8_t)>(base+ForceFn)(scene,state);};
    api.activate=[base](const Uuid& resource,bool enable,bool freeMission){
        alignas(16) uint8_t key[16];std::copy(resource.begin(),resource.end(),key);
        if(freeMission)reinterpret_cast<void(*)(const uint8_t*,uint8_t,uint8_t)>(base+ActivateFree)(key,enable?1:0,0);
        else reinterpret_cast<void(*)(const uint8_t*,uint8_t)>(base+ActivateLarge)(key,enable?1:0);};
    // Mod-owned, for the process's life: a streaming handle, the Location as an engine String (header 0x10 before the
    // text: reference count, cached hash 0xffffffff = not computed, length; a count the engine's releases never bring
    // to its last one) with its {String, hash} pair, and a zeroed scene record.
    struct Slot {uint64_t handlePointer;uint64_t handle[2];struct {const char* text;uint32_t hash,pad;} location;
        struct {uint32_t count,hash,length,capacity;char text[256];} string;alignas(16) uint8_t record[RecordSize];bool ready;};
    static Slot slots[size_t(Kind::Count)];
    auto slotFor=[](Kind k)->Storage{
        const auto& info=arenakinds::info(k);
        if(!arenakinds::refusal(info).empty())return {};
        Slot& x=slots[size_t(k)];
        if(!x.ready){
            const std::string path=info.objectsLocation;
            if(path.size()>=sizeof x.string.text)return {};
            x.string.count=0x10000000;x.string.hash=0xffffffff;x.string.length=uint32_t(path.size());x.string.capacity=uint32_t(sizeof x.string.text);
            std::copy(path.begin(),path.end(),x.string.text);x.string.text[path.size()]=0;
            x.location.text=x.string.text;x.location.hash=0xffffffff;x.location.pad=0;
            x.handle[0]=x.handle[1]=0;x.handlePointer=reinterpret_cast<uint64_t>(&x.handle[0]);x.ready=true;}
        return Storage{reinterpret_cast<uint64_t>(&x.handlePointer),reinterpret_cast<uint64_t>(&x.location),reinterpret_cast<uint64_t>(&x.record[0])};};
    api.storageFor=slotFor;
    api.storage=[slotFor](Boss b){return slotFor(arenakinds::ofBoss(b));};
    auto manager=[base]{return *reinterpret_cast<uint64_t*>(base+StreamSlot);};
    api.link=[base,manager](uint64_t ref,uint64_t location,const Uuid& target){
        alignas(16) uint8_t key[16];std::copy(target.begin(),target.end(),key);
        reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,const uint8_t*)>(base+StreamLinkFn)(manager(),ref,location,key);};
    api.request=[base,manager](uint64_t ref,uint8_t level){reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t)>(base+StreamAskFn)(manager(),ref,level);};
    api.unlink=[base,manager](uint64_t ref){reinterpret_cast<void(*)(uint64_t,uint64_t)>(base+StreamUnlinkFn)(manager(),ref);};
    api.place=[](uint64_t record,const std::array<double,3>& at,float radius){
        auto p=reinterpret_cast<uint8_t*>(record);std::fill(p,p+RecordSize,uint8_t(0));
        std::copy(reinterpret_cast<const uint8_t*>(at.data()),reinterpret_cast<const uint8_t*>(at.data())+24,p+RecordPosition);
        std::copy(reinterpret_cast<const uint8_t*>(&radius),reinterpret_cast<const uint8_t*>(&radius)+4,p+RecordRadius);};
    api.poke=[](uint64_t at,uint64_t value){*reinterpret_cast<uint64_t*>(at)=value;};
    api.poke32=[](uint64_t at,uint32_t value){*reinterpret_cast<uint32_t*>(at)=value;};
    // list / unlist: the caller binds the spawners' adapters (0x2a1cc50 / 0x2a270c0 on a collection of its own).
#else
    (void)base;
#endif
    return api;
}
uint64_t streamingManager(const discovery::Sampler& s,std::string& why){return streamManager(s,why);}
bool collectionObjects(const discovery::Sampler& s,uint64_t collection,std::vector<uint64_t>& out){return objects(s,collection,out);}
std::string cString(const discovery::Sampler& s,uint64_t at){return cstr(s,at);}
std::string referenceText(const discovery::Sampler& s,uint64_t ref){return describe(s,link(s,ref));}
std::vector<uint64_t> registeredScenes(const discovery::Sampler& s){Tree t;std::string why;if(!tree(s,t,why))return {};return t.all;}
}
