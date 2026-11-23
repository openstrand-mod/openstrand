#include "arenaload.h"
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
Uuid uuid(const char* digits){Uuid u{};for(size_t i=0;i<16;++i)u[i]=uint8_t(std::stoul(std::string(digits+2*i,2),nullptr,16));return u;}
bool zero(const Uuid& u){return std::all_of(u.begin(),u.end(),[](uint8_t b){return b==0;});}
struct Pin {uint64_t rva;std::array<uint8_t,16> bytes;};
const Pin ForcePin{ForceFn,{0x48,0x85,0xc9,0x74,0x0b,0x88,0x91,0x30,0x03,0x00,0x00,0xe9,0xc0,0xe8,0xff,0xff}};
const Pin ReevaluatePin{Reevaluate,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x50,0x48}};
const Pin LargePin{ActivateLarge,{0x40,0x53,0x57,0x41,0x56,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x10,0xa0,0xb9,0x01}};
const Pin FreePin{ActivateFree,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0xcd}};
bool pinned(const discovery::Sampler& s,const Pin& p){
#ifdef MUTANT_ARENALOAD_PIN
    (void)s;(void)p;return true;
#else
    std::array<uint8_t,16> got{};return rd(s,s.base+p.rva,got)&&got==p.bytes;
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
    if(!rd(s,s.base+CatcherSlot,C)||!C||!rd(s,C+TerritoryCount,n)||!rd(s,C+TerritoryArray,array)||!array)return t;
    for(int32_t i=0;i<n&&i<4096;++i){uint64_t T=0;Uuid u{};
        if(!rd(s,array+8*uint64_t(i),T)||!T||!rd(s,T+8,u)||u!=key)continue;
        if(!t.listed++){t.at=T;rd(s,T+TerritoryScene,t.scene);rd(s,T+TerritoryResource,t.resource);if(t.resource)t.body=link(s,t.resource+ResourceBody);}}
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
}
Uuid sceneUuid(Boss b){return uuid(b==Boss::Titan?"417f324c37f141738f46ec77921743d7":"20c856a9f6eb4f9686f2030869ef3a28");}
Uuid territoryUuid(Boss b){return uuid(b==Boss::Titan?"25077d01fc7d3cc5a0e6b02e0e77d380":"7506205c5d4933c09ab82d917f223e75");}
uint8_t catcherType(Boss b){return b==Boss::Titan?3:2;}
std::optional<Command> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(w.size()<2)return std::nullopt;
#ifndef MUTANT_ARENALOAD_STAMP
    if(stamp.empty()||w.back()!=stamp)return std::nullopt;
#else
    (void)stamp;
#endif
    w.pop_back();Command c;
    auto boss=[](const std::string& t)->std::optional<Boss>{if(t=="titan")return Boss::Titan;if(t=="whale")return Boss::Whale;return std::nullopt;};
    if(w[0]=="arenaloaded"&&w.size()==1){c.verb=Verb::Loaded;return c;}
    if(w[0]=="arenaunload"&&w.size()==1){c.verb=Verb::Unload;return c;}
    if(w[0]=="arenascene"&&w.size()==2){
        c.verb=Verb::Scene;c.boss=boss(w[1]);
        if(c.boss){c.uuid=sceneUuid(*c.boss);return c;}
        if(w[1].size()!=32||w[1].find_first_not_of("0123456789abcdef")!=std::string::npos)return std::nullopt;
        c.uuid=uuid(w[1].c_str());if(zero(c.uuid))return std::nullopt;
        return c;}
    if(w[0]=="arenaload"&&(w.size()==2||w.size()==3)){
        c.verb=Verb::Load;c.boss=boss(w[1]);if(!c.boss)return std::nullopt;
        if(w.size()==3){if(w[2]!="0"&&w[2]!="1"&&w[2]!="2")return std::nullopt;c.mode=uint32_t(w[2][0]-'0');}
        c.uuid=sceneUuid(*c.boss);return c;}
    return std::nullopt;
}
bool scene(const discovery::Sampler& s,const Command& c,const Gate& g,const Api& api,const State& state,const Log& log){
    const std::string head=std::string("ARENASCENE ")+(c.boss?name(*c.boss):text(c.uuid).c_str())+": ";
    if(auto why=gateWhy(g);!why.empty()){log(head+"refused: "+why+"\n");return false;}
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
            out<<head<<"chain["<<i<<"] graph: "<<describe(s,link(s,rows[i].at+SceneGraph))<<"; override graph: "<<describe(s,link(s,rows[i].at+SceneOverrideGraph))<<"\n";}}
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
        std::string verdict;const auto d=decide(s,*c.boss,0,g,api,state,verdict);
        if(d)out<<head<<"arenaload would ask for scene "<<hex(d->rows[d->large].at)<<" original "<<text(d->rows[d->large].original)<<" ("<<(d->large?"an ancestor of the arena's scene":"the arena's scene itself")
                <<"): "<<(d->useFact?"the mission's activation fact, then ":"")<<"the forced state; nothing written by this command\n";
        else out<<head<<"arenaload would refuse: "<<verdict<<"\n";}
    log(out.str());return true;
}
bool load(const discovery::Sampler& s,const Command& c,const Gate& g,const Api& api,State& state,const Log& log){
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
    State next;next.active=true;next.boss=boss;next.large=L.at;next.largeUuid=L.original;next.freeMission=d->freeMission;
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
Progress loaded(const discovery::Sampler& s,const Gate& g,const State& state,const Log& log){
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
bool unload(const discovery::Sampler& s,const Gate& g,const Api& api,State& state,const Log& log){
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
Api native(uint64_t base){
    Api api;api.lookup=arenaplan::native(base);
#ifdef _WIN32
    api.force=[base](uint64_t scene,uint8_t state){reinterpret_cast<void(*)(uint64_t,uint8_t)>(base+ForceFn)(scene,state);};
    api.activate=[base](const Uuid& resource,bool enable,bool freeMission){
        alignas(16) uint8_t key[16];std::copy(resource.begin(),resource.end(),key);
        if(freeMission)reinterpret_cast<void(*)(const uint8_t*,uint8_t,uint8_t)>(base+ActivateFree)(key,enable?1:0,0);
        else reinterpret_cast<void(*)(const uint8_t*,uint8_t)>(base+ActivateLarge)(key,enable?1:0);};
#else
    (void)base;
#endif
    return api;
}
}
