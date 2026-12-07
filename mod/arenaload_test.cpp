#include "arenaload.h"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod::arenaload;
namespace plan=mod::arenaplan;
// A fake game: a scene manager with a global root, the mission's large scene under it and the arena's scene under that;
// the mission record of arenaplan's fake; a catcher manager; the area. force() writes the forced state as the game does.
struct World {
    static constexpr uint64_t B=0x140000000,MG=0x100000,RA=0x110000,AA=0x118000,ROOT=0x200000,LARGE=0x201000,ARENA=0x202000,OTHER=0x203000,EXT=0x204000;
    static constexpr uint64_t FC=0x560000,FOA=0x561000,TT=0x562000,E3=0x563000,C3=0x564000,BK=0x565000;
    static constexpr uint64_t SMO=0x500000,REF=0x510000,HANDLE=0x511000,LOC=0x512000,LTXT=0x513000,REC=0x514000,SE=0x520000,COLL=0x530000,OA=0x531000,X1=0x540000,X2=0x541000,BH=0x550000,BE=0x551000;
    static constexpr uint64_t S=0x300000,R=0x310000,M=0x320000,C=0x330000,F=0x340000,U=0x341000,CM=0x400000,TA=0x410000,T=0x420000,RES=0x430000,H=0x440000,E=0x450000,TXT=0x460000,BODY=0x470000,AR=0x480000;
    std::map<uint64_t,uint8_t> memory;
    struct Call {char what;uint64_t scene;unsigned value;Uuid key;bool freeMission;};
    std::optional<Uuid> linkGives;   // a link that lands on another entry
    bool poolTakes=true;             // the pool write reads back as written
    std::vector<Call> calls;unsigned lookups=0;std::string logged;std::function<void(uint64_t)> hook;
    State state;Boss boss;
    const Uuid resourceKey{{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16}},largeKey{{16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1}};
    template<class V> void put(uint64_t at,const V& v){auto p=reinterpret_cast<const uint8_t*>(&v);for(size_t i=0;i<sizeof v;++i)memory[at+i]=p[i];}
    template<class V> V get(uint64_t at){V v{};auto p=reinterpret_cast<uint8_t*>(&v);for(size_t i=0;i<sizeof v;++i)p[i]=memory.at(at+i);return v;}
    void pin(uint64_t rva,std::initializer_list<uint8_t> bytes){uint64_t at=B+rva;for(uint8_t b:bytes)memory[at++]=b;}
    void sceneAt(uint64_t at,const Uuid& original,uint64_t parent,int32_t type){
        for(uint64_t i=0;i<0x3a0;++i)memory[at+i]=0;
        put(at,B+SceneClass);Uuid own=original;own[15]^=0x55;put(at+SceneUuid,own);put(at+SceneOriginal,original);put(at+SceneParent,parent);
        put(at+SceneType,type);put(at+SceneActive,uint8_t(3));put(at+SceneEnabled,uint8_t(1));
    }
    void list(std::initializer_list<uint64_t> scenes){put(MG+AllCount,int32_t(scenes.size()));uint64_t at=AA;for(uint64_t p:scenes){put(at,p);at+=8;}}
    explicit World(Boss b=Boss::Titan,uint64_t klass=plan::MainClass):boss(b){
        put(B+ManagerSlot,MG);put(MG+ManagerState,uint32_t(1));put(MG+RootCount,int32_t(1));put(MG+RootArray,RA);put(RA,ROOT);put(MG+AllArray,AA);
        for(uint64_t i=0;i<64;++i)memory[AA+i]=0;
        sceneAt(ROOT,Uuid{{0x70}},0,3);put(ROOT+SceneOpen,uint8_t(1));put(ROOT+SceneStream,uint8_t(2));put(ROOT+SceneExtension,EXT);for(uint64_t i=0;i<0x30;++i)memory[EXT+i]=0;put(EXT+0x28,uint8_t(1));
        sceneAt(LARGE,largeKey,ROOT,1);put(LARGE+SceneCondition,uint64_t(0x999000));
        sceneAt(ARENA,sceneUuid(b),LARGE,2);put(ARENA+SceneObjects,H);
        put(H,E);put(H+8,uint64_t(0));put(E,TXT);put(E+EntryUuid,Uuid{{0x61}});put(E+EntryObject,uint64_t(0));put(E+EntryLinks,uint32_t(1));
        const char* location="ds/levels/arena_file";for(size_t i=0;i<=strlen(location);++i)memory[TXT+i]=uint8_t(location[i]);
        list({ROOT,LARGE,ARENA});
        // arenaplan's mission record: resource M, scene resource C naming the large scene, activation fact F.
        put(B+plan::MissionSlot,S);put(R,M);put(M,B+klass);put(M+8,resourceKey);put(M+0x38,uint64_t(b==Boss::Titan?20610:25640));put(M+0x88,uint16_t(200));
        put(M+(klass==plan::FreeClass?0xb8:0x128),C);put(C,B+plan::SceneClass);put(C+0x20,largeKey);put(C+0x30,F);put(C+0x38,uint64_t(0));
        put(F,B+plan::FactClass);put(F+8,Uuid{{0xaa}});put(U,B+plan::FactClass);put(U+8,Uuid{{0xbb}});
        pin(plan::Lookup,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x0f,0x5e,0xc2});
        pin(ForceFn,{0x48,0x85,0xc9,0x74,0x0b,0x88,0x91,0x30,0x03,0x00,0x00,0xe9,0xc0,0xe8,0xff,0xff});
        pin(Reevaluate,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x50,0x48});
        pin(ActivateLarge,{0x40,0x53,0x57,0x41,0x56,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x10,0xa0,0xb9,0x01});
        pin(ActivateFree,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0xcd});
        put(B+mod::game::DSCatcherManager::Slot,CM);put(CM+mod::game::DSCatcherManager::TerritoryCount,int32_t(0));put(CM+mod::game::DSCatcherManager::Territories,TA);put(TA,T);
        put(B+AreaSlot,AR);put(AR+AreaValid,uint8_t(1));put(AR+AreaId,uint16_t(200));
        // The streaming manager and the mod's own storage (a clean handle, the Location, a zeroed record).
        put(B+StreamSlot,SMO);for(uint64_t i=0;i<0x100;++i)memory[SMO+i]=0;put(SMO,B+StreamClass);
        put(B+StreamClass+0x10,B+StreamLinkFn);put(B+StreamClass+0x20,B+StreamUnlinkFn);put(B+StreamClass+0x38,B+StreamAskFn);
        pin(StreamLinkFn,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57});
        pin(StreamAskFn,{0x48,0x8b,0x02,0x4c,0x8b,0x08,0x4d,0x85,0xc9,0x74,0x20,0x49,0x83,0x79,0x10,0x00});
        pin(StreamRequestFn,{0x40,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,0x9f,0x1e,0x18});
        pin(StreamReleaseFn,{0x40,0x56,0x41,0x54,0x48,0x81,0xec,0x88,0x00,0x00,0x00,0x80,0xb9,0x99,0x00,0x00});
        pin(StreamUnlinkFn,{0x40,0x56,0x57,0x48,0x83,0xec,0x28,0x80,0xb9,0x99,0x00,0x00,0x00,0x00,0x48,0x8b});
        put(REF,HANDLE);put(HANDLE,uint64_t(0));put(HANDLE+8,uint64_t(0));put(LOC,LTXT);put(LOC+8,uint64_t(0xffffffff));
        const char* path=objectsLocation(b);for(size_t i=0;i<=strlen(path);++i)memory[LTXT+i]=uint8_t(path[i]);
        for(uint64_t i=0;i<RecordSize;++i)memory[REC+i]=0;
    }
    // The open world: the arena's scene is not part of its tree.
    static World open(Boss b=Boss::Titan){World w(b);w.list({ROOT,LARGE});return w;}
    // The game's side of the stream: the collection arrives with the territory in it; later the body data.
    void arrive(){
        put(HANDLE+8,(uint64_t(0xf8)<<52)|SMO);put(SE+EntryObject,COLL);
        for(uint64_t i=0;i<0x60;++i){memory[COLL+i]=0;}
        put(COLL,B+CollectionClass);put(COLL+CollectionCount,int32_t(3));put(COLL+CollectionArray,OA);
        put(OA,X1);put(OA+8,T);put(OA+16,X2);
        for(uint64_t x:{X1,X2}){put(x,B+0x3d00000+x%0x1000);put(x+8,Uuid{{0x42,uint8_t(x>>12)}});}
        for(uint64_t i=0;i<0x200;++i)memory[T+i]=0;
        put(T,B+mod::game::DSCatcherTerritoryLocator::Vtable);put(T+8,territoryUuid(boss));put(T+mod::game::DSCatcherTerritoryLocator::Resource,RES);put(T+mod::game::DSCatcherTerritoryLocator::Centre,std::array<double,3>{-560.0,300.0,125.0});put(T+mod::game::DSCatcherTerritoryLocator::Radius,280.0f);
        put(RES+mod::game::BtUnitResource::Body,BH);put(BH,BE);put(BH+8,uint64_t(0));put(BE,LTXT);put(BE+EntryUuid,Uuid{{0x62}});put(BE+EntryObject,uint64_t(0));put(BE+EntryLinks,uint32_t(1));
    }
    void bodyIn(){put(BH+8,uint64_t(0xf9)<<52);put(BE+EntryObject,BODY);}
    std::string order()const{std::string o;for(const auto& c:calls)o+=c.what;return o;}
    // The game's side of a finished load: the scenes loaded, the territory listed with its record, the body streamed.
    void streamed(){
        put(LARGE+SceneStream,uint8_t(2));put(LARGE+SceneActive,uint8_t(1));put(ARENA+SceneStream,uint8_t(2));put(ARENA+SceneActive,uint8_t(1));
        put(CM+mod::game::DSCatcherManager::TerritoryCount,int32_t(1));put(T+8,territoryUuid(boss));put(T+mod::game::DSCatcherTerritoryLocator::Scene,ARENA);put(T+mod::game::DSCatcherTerritoryLocator::Resource,RES);
        put(RES+mod::game::BtUnitResource::Body,H+0x100);put(H+0x100,E+0x100);put(H+0x108,uint64_t(0xf9)<<52);
        put(E+0x100,TXT);put(E+0x100+EntryUuid,Uuid{{0x62}});put(E+0x100+EntryObject,BODY);put(E+0x100+EntryLinks,uint32_t(1));
        for(uint64_t i=0;i<0x60;++i){memory[COLL+i]=0;}
        put(COLL,B+CollectionClass);put(COLL+CollectionCount,int32_t(2));put(COLL+CollectionArray,OA);put(OA,X1);put(OA+8,T);
        for(uint64_t x:{T,TT})for(uint64_t i=0;i<0x200;++i)if(!memory.count(x+i))memory[x+i]=0;
        put(T,B+mod::game::DSCatcherTerritoryLocator::Vtable);put(TT,B+mod::game::DSCatcherTerritoryLocator::Vtable);put(TT+8,Uuid{{0x99}});put(TT+mod::game::DSCatcherTerritoryLocator::Resource,RES);put(X1,B+0x3d00000);put(X1+8,Uuid{{0x42}});
        for(uint64_t i=0;i<0x60;++i){memory[FC+i]=0;memory[C3+i]=0;}
        put(FC,B+CollectionClass);put(FC+CollectionCount,int32_t(2));put(FC+CollectionArray,FOA);put(FOA,X1);put(FOA+8,TT);
        put(H+8,uint64_t(0xf8)<<52);put(E+EntryObject,FC);
        put(C3,B+CollectionClass);put(C3+CollectionCount,int32_t(1));put(C3+CollectionArray,FOA+0x100);put(FOA+0x100,ARENA);
        put(E3,TXT);put(E3+EntryUuid,Uuid{{0x63}});put(E3+EntryObject,C3);put(E3+EntryLinks,uint32_t(1));
        for(uint64_t i=0;i<2*BucketSize;++i)memory[BK+i]=0;
        put(SMO+StreamMap,BK);put(SMO+StreamMapSize,uint32_t(2));put(BK+BucketSize,uint32_t(5));put(BK+BucketSize+BucketCount,int32_t(2));put(BK+BucketSize+BucketEntries,FOA+0x200);put(FOA+0x200,E);put(FOA+0x208,E3);
        put(ARENA+0x80,COLL);sceneAt(OTHER,Uuid{{0x77}},ARENA,2);put(ARENA+SceneChildCount,int32_t(1));put(ARENA+SceneChildCount+8,OA+0x100);put(OA+0x100,OTHER);
    }
    bool read(uint64_t a,void* p,size_t n){if(hook)hook(a);for(size_t i=0;i<n;++i){auto it=memory.find(a+i);if(it==memory.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;}
    mod::discovery::Sampler sampler(){mod::discovery::Sampler s([this](uint64_t a,void* p,size_t n){return read(a,p,n);},B);s.sections.push_back({B,0x3b00000,true});return s;}   // the pinned code (codepins.h checks it lies in an executable section)
    Api api(){
        Api a;a.lookup=[this](uint64_t records,uint64_t id,uint8_t kinds){++lookups;REQUIRE(records==S+plan::Records&&kinds==0xff);REQUIRE(id==(boss==Boss::Titan?20610u:25640u));return R;};
        a.force=[this](uint64_t scene,uint8_t value){calls.push_back({'f',scene,value,{},false});put(scene+SceneForced,value);};
        a.activate=[this](const Uuid& key,bool enable,bool freeMission){calls.push_back({'a',0,enable,key,freeMission});};
        a.storage=[](Boss){return Storage{REF,LOC,REC};};
        a.link=[this](uint64_t ref,uint64_t location,const Uuid& target){calls.push_back({'l',ref,0,target,false});REQUIRE(ref==REF&&location==LOC);
            put(HANDLE,SE);put(HANDLE+8,SMO);put(SE,LTXT);put(SE+8,uint64_t(0));put(SE+EntryUuid,linkGives?*linkGives:target);put(SE+EntryObject,uint64_t(0));put(SE+EntryLinks,uint64_t(1));};
        a.request=[this](uint64_t ref,uint8_t level){calls.push_back({'r',ref,level,{},false});if(!level){put(HANDLE+8,SMO);put(SE+EntryObject,uint64_t(0));}};
        a.unlink=[this](uint64_t ref){calls.push_back({'u',ref,0,{},false});put(HANDLE,uint64_t(0));};
        a.place=[this](uint64_t record,const std::array<double,3>& at,float radius){calls.push_back({'p',record,0,{},false});put(record+RecordPosition,at);put(record+RecordRadius,radius);};
        a.poke=[this](uint64_t at,uint64_t value){calls.push_back({'k',at,unsigned(value!=0),{},false});put(at,value);};
        a.list=[this](uint64_t territory){calls.push_back({'L',territory,0,{},false});put(CM+mod::game::DSCatcherManager::TerritoryCount,int32_t(1));put(TA,territory);};
        a.unlist=[this](uint64_t territory){calls.push_back({'U',territory,0,{},false});put(CM+mod::game::DSCatcherManager::TerritoryCount,int32_t(0));};
        a.poke32=[this](uint64_t at,uint32_t value){calls.push_back({'w',at,value,{},false});put(at,poolTakes||value==1?value:uint32_t(7));};
        return a;
    }
    Command command(const std::string& words){auto c=parse(words+" run","run");REQUIRE(c);return *c;}
    bool probe(Gate g={true,true,true}){auto s=sampler();return scene(s,command(std::string("arenascene ")+(boss==Boss::Titan?"titan":"whale")),g,api(),state,[this](const std::string& r){logged+=r;});}
    bool ask(uint32_t mode=0,Gate g={true,true,true}){auto s=sampler();
        return load(s,command(std::string("arenaload ")+(boss==Boss::Titan?"titan scene ":"whale scene ")+std::to_string(mode)),g,api(),state,[this](const std::string& r){logged+=r;});}
    bool stream(Gate g={true,true,true},bool templated=false){auto s=sampler();
        return load(s,command(std::string("arenaload ")+(boss==Boss::Titan?"titan":"whale")+(templated?" template":"")),g,api(),state,[this](const std::string& r){logged+=r;});}
    Progress poll(Gate g={true,true,true}){auto s=sampler();return loaded(s,g,api(),state,[this](const std::string& r){logged+=r;});}
    bool giveBack(Gate g={true,true,true}){auto s=sampler();return unload(s,g,api(),state,[this](const std::string& r){logged+=r;});}
    bool has(const std::string& part)const{return logged.find(part)!=std::string::npos;}
};
// A refused load wrote nothing, called nothing and kept no receipt.
template<class Change> void refused(Change change,uint32_t mode=0,Boss boss=Boss::Titan,uint64_t klass=plan::MainClass){
    World w(boss,klass);change(w);const auto before=w.memory;
    REQUIRE(!w.ask(mode));REQUIRE(w.calls.empty());REQUIRE(w.memory==before);REQUIRE(!w.state.active);REQUIRE(w.has("nothing written"));
}
int main(){try{
    REQUIRE(parse("arenascene titan run","run")->verb==Verb::Scene);REQUIRE(parse("arenascene whale run","run")->boss==Boss::Whale);
    {auto c=parse("arenascene 0102030405060708090a0b0c0d0e0f10 run","run");REQUIRE(c&&!c->boss&&c->uuid[0]==1&&c->uuid[15]==0x10);}
    {auto c=parse("arenaload whale scene 2 run\n","run");REQUIRE(c&&c->verb==Verb::Load&&c->boss==Boss::Whale&&c->mode==2&&c->sceneRoute);}
    {auto c=parse("arenaload titan run","run");REQUIRE(c&&c->verb==Verb::Load&&!c->sceneRoute&&!c->templateRoute&&c->boss==Boss::Titan);}
    {auto c=parse("arenaload whale template run","run");REQUIRE(c&&c->verb==Verb::Load&&!c->sceneRoute&&c->templateRoute&&c->boss==Boss::Whale);}
    REQUIRE(!parse("arenaload whale template 1 run","run"));
    REQUIRE(parse("arenaload titan scene run","run")->sceneRoute);REQUIRE(parse("arenaloaded run","run")->verb==Verb::Loaded);REQUIRE(parse("arenaunload run","run")->verb==Verb::Unload);
    for(auto t:{"arenaload titan old","arenaload titan","arenaload catcher run","arenaload titan 3 run","arenaload titan 0 run","arenaload titan scene 3 run","arenaload titan scene 0 1 run","arenaload titan stream run","arenaloaded 1 run","arenaunload titan whale run","arenaunload catcher run",
                "arenascene run","arenascene 0102 run","arenascene 0102030405060708090A0B0C0D0E0F10 run","arenascene 00000000000000000000000000000000 run","arenaplan titan run"})REQUIRE(!parse(t,"run"));
    REQUIRE(!parse("arenaload titan run",""));
    REQUIRE(mod::arenaplan::hexUuid(sceneUuid(Boss::Titan))=="417f324c37f141738f46ec77921743d7"&&mod::arenaplan::hexUuid(territoryUuid(Boss::Whale))=="7506205c5d4933c09ab82d917f223e75");
    REQUIRE(catcherType(Boss::Titan)==3&&catcherType(Boss::Whale)==2);
    // The probe: everything read, nothing written or asked, in the world (unloaded) and with the arena streamed.
    for(auto boss:{Boss::Titan,Boss::Whale}){
        World w(boss);const auto before=w.memory;REQUIRE(w.probe());REQUIRE(w.calls.empty()&&w.memory==before);
        REQUIRE(w.has("1 top-level scenes, 3 registered scenes; current area 200"));REQUIRE(w.has("global scene 0x200000"));REQUIRE(w.has("ds GlobalForMission"));
        REQUIRE(w.has("chain[0] scene 0x202000"));REQUIRE(w.has("type 2 OwnedByParent"));REQUIRE(w.has("chain[1] scene 0x201000"));REQUIRE(w.has("chain[2] scene 0x200000"));
        REQUIRE(w.has("Location \"ds/levels/arena_file\" UUID 61000000000000000000000000000000"));REQUIRE(w.has("not loaded"));
        REQUIRE(w.has("large scene 100f0e0d0c0b0a090807060504030201"));REQUIRE(w.has("it is the arena's scene or one of its ancestors"));
        REQUIRE(w.has("territory "+mod::arenaplan::hexUuid(territoryUuid(boss))+" listed 0 time(s)"));
        REQUIRE(w.has("arenaload scene would ask for scene 0x201000"));REQUIRE(w.has("the mission's activation fact, then the forced state"));
        World loaded(boss);loaded.streamed();const auto then=loaded.memory;REQUIRE(loaded.probe());REQUIRE(loaded.calls.empty()&&loaded.memory==then);
        REQUIRE(loaded.has("listed 1 time(s): 0x420000 scene record 0x202000 resource 0x430000"));REQUIRE(loaded.has("flags 0xf9 loaded object 0x470000"));
        REQUIRE(loaded.has("arenaload scene would refuse"));
        REQUIRE(loaded.has("the territory is in the scene's collection (+0x80 0x530000, index 1)"));REQUIRE(loaded.has("its unit resource is in none of the scene's collections"));
        REQUIRE(loaded.has("child[0] scene 0x203000"));REQUIRE(loaded.has("child[0] objects: no handle"));
        REQUIRE(loaded.has("instance 0x530000: 2 objects"));REQUIRE(loaded.has("instance [0] 0x3d00000 42000000000000000000000000000000 0x540000 [1] 0x3daf128"));
        REQUIRE(loaded.has("file 0x560000: 2 objects"));REQUIRE(loaded.has("[1] 0x3daf128 99000000000000000000000000000000 0x562000"));
        REQUIRE(loaded.has("territory instance 0x420000 against the file's object 1 0x562000 (same class), differing qwords of 0x200:"));
        REQUIRE(loaded.has("instance/template +0x8 "));REQUIRE(loaded.has(" +0x1e0 0x202000/0x0"));
        REQUIRE(loaded.has("the arena's scene 0x202000 is object 0 of collection 0x564000 of entry 0x563000 Location \"ds/levels/arena_file\" UUID 63000000000000000000000000000000"));
        REQUIRE(loaded.has("streaming map: 2 buckets, 2 entries, 2 loaded collections read, 1 holder(s) found"));}
    {World w;w.list({World::ROOT,World::LARGE});REQUIRE(w.probe());REQUIRE(w.has("0 registered scene(s)"));REQUIRE(w.has("not part of this world's scene tree"));REQUIRE(w.has("NOT the arena's scene"));REQUIRE(w.has("arenaload scene would refuse"));}
    for(unsigned i=0;i<3;++i){World w;Gate g{true,true,true};if(i==0)g.lab=false;if(i==1)g.thread=false;if(i==2)g.loaded=false;const auto before=w.memory;
        REQUIRE(!w.probe(g));REQUIRE(!w.ask(0,g));REQUIRE(w.poll(g)==Progress::Refused);REQUIRE(!w.giveBack(g));REQUIRE(w.calls.empty()&&!w.lookups&&w.memory==before);}
    // The load: the fact first, then the forced state; only what was checked.
    for(auto boss:{Boss::Titan,Boss::Whale}){
        World w(boss);REQUIRE(w.ask());REQUIRE(w.calls.size()==2);
        REQUIRE(w.calls[0].what=='a'&&w.calls[0].value==1&&w.calls[0].key==w.resourceKey&&!w.calls[0].freeMission);
        REQUIRE(w.calls[1].what=='f'&&w.calls[1].scene==World::LARGE&&w.calls[1].value==1);
        REQUIRE(w.state.active&&w.state.forced&&w.state.factSet&&w.state.large==World::LARGE&&w.state.largeUuid==w.largeKey&&w.state.boss==boss);
        REQUIRE(w.get<uint8_t>(World::LARGE+SceneForced)==1&&w.get<uint8_t>(World::ARENA+SceneForced)==0&&w.get<uint8_t>(World::ROOT+SceneForced)==0);
        REQUIRE(w.has("ActivateMissionLargeScene 0x33c7010(resource UUID 0102030405060708090a0b0c0d0e0f10, 1)"));REQUIRE(w.has("forced state reads 1"));}
    {World w;REQUIRE(w.ask(1));REQUIRE(w.calls.size()==1&&w.calls[0].what=='a');REQUIRE(w.state.factSet&&!w.state.forced);}
    {World w;REQUIRE(w.ask(2));REQUIRE(w.calls.size()==1&&w.calls[0].what=='f');REQUIRE(!w.state.factSet&&w.state.forced);}
    {World w(Boss::Titan,plan::FreeClass);REQUIRE(w.ask());REQUIRE(w.calls.size()==2&&w.calls[0].freeMission&&w.state.freeMission);REQUIRE(w.has("ActivateFreeMissionScene 0x33c6e50"));}
    // Not the mission's scene, no condition: the forced state alone. A resting unloading fact the export clears is no refusal.
    {World w;w.put(World::C+0x20,Uuid{{0x33}});w.put(World::LARGE+SceneCondition,uint64_t(0));REQUIRE(w.ask());REQUIRE(w.calls.size()==1&&w.calls[0].what=='f'&&!w.state.factSet);}
    {World w;w.put(World::C+0x38,World::U);w.put(World::LARGE+SceneForceUnloadFact,World::U);w.put(World::LARGE+SceneForceUnload,uint8_t(1));REQUIRE(w.ask());REQUIRE(w.calls.size()==2);}
    // A scene with no global root above it is asked for itself.
    {World w;w.put(World::LARGE+SceneParent,uint64_t(0));REQUIRE(w.ask(2));REQUIRE(w.calls.size()==1&&w.calls[0].scene==World::LARGE);}
    // Refusals, one per protection.
    refused([](World& w){w.put(World::B+ForceFn+5,uint8_t(0x90));});
    refused([](World& w){w.put(World::B+Reevaluate,uint8_t(0x90));});
    refused([](World& w){w.put(World::B+ActivateLarge,uint8_t(0x90));});
    refused([](World& w){w.put(World::B+ActivateFree,uint8_t(0x90));},0,Boss::Titan,plan::FreeClass);
    refused([](World& w){w.put(World::LARGE,uint64_t(World::B+0x123456));});                       // class
    {World w;REQUIRE(w.ask());w.calls.clear();const auto before=w.memory;REQUIRE(!w.ask());REQUIRE(w.calls.empty()&&w.memory==before&&w.state.active);REQUIRE(w.has("arenaunload first"));}   // once
    refused([](World& w){w.put(World::MG+ManagerState,uint32_t(3));});                             // manager
    refused([](World& w){w.list({World::ROOT,World::LARGE});});                                    // not registered
    refused([](World& w){w.sceneAt(World::OTHER,sceneUuid(Boss::Titan),World::LARGE,2);w.list({World::ROOT,World::LARGE,World::ARENA,World::OTHER});});   // unique
    refused([](World& w){w.put(World::LARGE+SceneStream,uint8_t(1));});                            // unloaded
    refused([](World& w){w.put(World::ARENA+SceneStream,uint8_t(2));});
    refused([](World& w){w.put(World::LARGE+SceneActive,uint8_t(1));});
    refused([](World& w){w.put(World::ROOT+SceneOpen,uint8_t(0));});                               // the parent does not update its children
    {World w;w.put(World::LARGE,uint64_t(World::B+SceneResourceClass));REQUIRE(w.ask());REQUIRE(w.calls.size()==2);}   // the other Scene class
    refused([](World& w){w.put(World::LARGE+SceneForced,uint8_t(2));});                            // forced by another
    refused([](World& w){w.put(World::LARGE+SceneForced,uint8_t(1));});
    refused([](World& w){w.put(World::ROOT+SceneForceUnload,uint8_t(1));});                        // force unload above
    refused([](World& w){w.put(World::LARGE+SceneForceUnload,uint8_t(1));w.put(World::LARGE+SceneForceUnloadFact,World::U);});   // not the mission's unloading fact
    refused([](World& w){w.streamed();w.put(World::LARGE+SceneStream,uint8_t(0));w.put(World::LARGE+SceneActive,uint8_t(3));w.put(World::ARENA+SceneStream,uint8_t(0));w.put(World::ARENA+SceneActive,uint8_t(3));});   // listed
    refused([](World& w){w.put(World::C+0x20,Uuid{{0x33}});});                                     // another mission scene, condition false
    refused([](World& w){w.put(World::C+0x20,Uuid{{0x33}});},1);
    refused([](World& w){w.put(World::C+0x30,uint64_t(0));},1);
    refused([](World& w){w.put(World::M+0x88,uint16_t(400));},0,Boss::Titan,plan::FreeClass);      // the game's own area gate
    refused([](World& w){w.memory.erase(World::AR+AreaValid);},0,Boss::Titan,plan::FreeClass);
    refused([](World& w){w.put(World::ROOT+SceneParent,World::ARENA);});                           // a loop
    refused([](World& w){w.put(World::RA,uint64_t(0x777000));});                                   // global ancestor not a root
    refused([](World& w){w.put(World::MG+AllCount,int32_t(70000));});
    {World w;const auto before=w.memory;bool armed=true;   // snapshot: the scene changes after the checks, before the calls
     w.hook=[&](uint64_t at){if(armed&&at==World::B+ActivateLarge){armed=false;w.put(World::LARGE+SceneStream,uint8_t(1));}};
     REQUIRE(!w.ask());REQUIRE(w.calls.empty()&&!w.state.active);w.hook=nullptr;w.put(World::LARGE+SceneStream,uint8_t(0));REQUIRE(w.memory==before);REQUIRE(w.has("changed during the checks"));}
    for(auto at:{World::B+ManagerSlot,World::MG+ManagerState,World::MG+AllCount,World::AA+16,World::ARENA+SceneParent,World::LARGE+SceneForced,World::LARGE+SceneStream,
                 World::LARGE+SceneForceUnload,World::ROOT+SceneType,World::ROOT+SceneOpen,World::LARGE+SceneBoost,World::B+ForceFn+15,World::B+Reevaluate+15,World::B+ActivateLarge+15})
        refused([at](World& w){w.memory.erase(at);});
    // Progress: refused without a load, waiting with each missing piece named, complete only with all of them.
    {World w;REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.has("asked for nothing"));REQUIRE(!w.giveBack());REQUIRE(w.calls.empty());}
    {World w;REQUIRE(w.ask());w.calls.clear();const auto before=w.memory;
     REQUIRE(w.poll()==Progress::Waiting);REQUIRE(w.has("the scene is not loaded (stream 0: unloaded, its streaming condition reads false)"));REQUIRE(w.has("the territory is not listed"));
     w.streamed();REQUIRE(w.poll()==Progress::Complete);REQUIRE(w.has("loaded: scene, territory 0x420000"));REQUIRE(w.calls.empty());
     w.put(World::LARGE+SceneStream,uint8_t(1));REQUIRE(w.poll()==Progress::Waiting);w.put(World::LARGE+SceneStream,uint8_t(2));
     w.put(World::ARENA+SceneStream,uint8_t(1));REQUIRE(w.poll()==Progress::Waiting);w.put(World::ARENA+SceneStream,uint8_t(2));
     w.put(World::T+mod::game::DSCatcherTerritoryLocator::Scene,uint64_t(0));REQUIRE(w.poll()==Progress::Waiting);w.put(World::T+mod::game::DSCatcherTerritoryLocator::Scene,World::ARENA);
     w.put(World::T+mod::game::DSCatcherTerritoryLocator::Resource,uint64_t(0));REQUIRE(w.poll()==Progress::Waiting);w.put(World::T+mod::game::DSCatcherTerritoryLocator::Resource,World::RES);
     w.put(World::H+0x108,uint64_t(0));REQUIRE(w.poll()==Progress::Waiting);w.put(World::H+0x108,uint64_t(0xf9)<<52);
     w.put(World::E+0x100+EntryObject,uint64_t(0));REQUIRE(w.poll()==Progress::Waiting);w.put(World::E+0x100+EntryObject,World::BODY);
     w.put(World::CM+mod::game::DSCatcherManager::TerritoryCount,int32_t(0));REQUIRE(w.poll()==Progress::Waiting);w.put(World::CM+mod::game::DSCatcherManager::TerritoryCount,int32_t(1));
     REQUIRE(w.poll()==Progress::Complete);REQUIRE(w.calls.empty());(void)before;}
    // Giving back: exactly what the load set, the forced state first.
    {World w;REQUIRE(w.ask());w.calls.clear();REQUIRE(w.giveBack());REQUIRE(w.calls.size()==2);
     REQUIRE(w.calls[0].what=='f'&&w.calls[0].scene==World::LARGE&&w.calls[0].value==0);REQUIRE(w.calls[1].what=='a'&&w.calls[1].value==0&&w.calls[1].key==w.resourceKey);
     REQUIRE(!w.state.active&&w.get<uint8_t>(World::LARGE+SceneForced)==0);REQUIRE(w.poll()==Progress::Refused);REQUIRE(!w.giveBack());REQUIRE(w.calls.size()==2);}
    {World w;REQUIRE(w.ask(2));w.calls.clear();REQUIRE(w.giveBack());REQUIRE(w.calls.size()==1&&w.calls[0].what=='f');}                 // no fact was set: none cleared
    {World w;REQUIRE(w.ask(1));w.calls.clear();REQUIRE(w.giveBack());REQUIRE(w.calls.size()==1&&w.calls[0].what=='a'&&w.calls[0].value==0);}
    {World w;REQUIRE(w.ask());w.calls.clear();Gate g{true,true,true};g.farFight=true;const auto before=w.memory;                     // a far fight borrows the territory
     REQUIRE(!w.giveBack(g));REQUIRE(w.calls.empty()&&w.state.active&&w.memory==before);}
    {World w;REQUIRE(w.ask());w.calls.clear();w.put(World::LARGE+SceneForced,uint8_t(2));REQUIRE(w.giveBack());                         // the game's own forced state is left
     REQUIRE(w.calls.size()==1&&w.calls[0].what=='a');REQUIRE(w.get<uint8_t>(World::LARGE+SceneForced)==2);REQUIRE(w.has("left alone"));}
    {World w;REQUIRE(w.ask());w.calls.clear();w.list({World::ROOT,World::ARENA});                                                    // the scene went with its world
     REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.has("no longer registered"));REQUIRE(w.giveBack());REQUIRE(w.calls.size()==1&&w.calls[0].what=='a');REQUIRE(!w.state.active);}
    {World w;REQUIRE(w.ask());w.calls.clear();w.put(World::B+ForceFn,uint8_t(0x90));const auto before=w.memory;REQUIRE(!w.giveBack());REQUIRE(w.calls.empty()&&w.state.active&&w.memory==before);}
    {World w;REQUIRE(w.ask());w.calls.clear();w.put(World::B+ActivateLarge,uint8_t(0x90));REQUIRE(!w.giveBack());REQUIRE(w.calls.empty()&&w.state.active);}
    // ---- By Location ----
    for(auto boss:{Boss::Titan,Boss::Whale}){
        World w=World::open(boss);REQUIRE(w.stream());REQUIRE(w.order()=="lr");REQUIRE(w.calls[0].key==objectsUuid(boss)&&w.calls[1].value==StreamLevel);
        REQUIRE(w.state.active&&w.state.stream&&w.state.entry==World::SE&&w.state.ref==World::REF&&w.state.manager==World::SMO&&w.state.record==World::REC);
        REQUIRE(w.has(std::string("Location \"")+objectsLocation(boss)+"\""));
        // progress: streaming, then the record and the listing, then the body data
        w.calls.clear();REQUIRE(w.poll()==Progress::Waiting);REQUIRE(w.calls.empty()&&w.has("the collection is streaming"));
        w.arrive();REQUIRE(w.poll()==Progress::Waiting);REQUIRE(w.order()=="pkL");REQUIRE(w.calls[1].scene==World::T+mod::game::DSCatcherTerritoryLocator::Scene&&w.calls[2].scene==World::T);
        REQUIRE(w.state.listed&&w.state.recordSet&&w.state.territory==World::T);REQUIRE(w.get<uint64_t>(World::T+mod::game::DSCatcherTerritoryLocator::Scene)==World::REC);
        REQUIRE(w.get<double>(World::REC+RecordPosition)==-560.0&&w.get<float>(World::REC+RecordRadius)==280.0f&&w.get<uint8_t>(World::REC+SceneActive)==0);
        REQUIRE(w.has("body data is not loaded yet"));
        w.calls.clear();REQUIRE(w.poll()==Progress::Waiting);REQUIRE(w.calls.empty());
        w.bodyIn();REQUIRE(w.poll()==Progress::Complete);REQUIRE(w.calls.empty());REQUIRE(w.has("loaded: collection 0x530000, territory 0x420000 listed"));
        REQUIRE(w.probe());REQUIRE(w.has("the mod's own reference: handle 0x511000 entry 0x520000 flags 0xf8 loaded"));REQUIRE(w.calls.empty());
        // giving back: unlisted, the record nulled, the request released, the reference unlinked
        REQUIRE(w.giveBack());REQUIRE(w.order()=="Ukru");REQUIRE(w.calls[0].scene==World::T&&w.calls[1].value==0&&w.calls[2].value==0);
        REQUIRE(!w.state.active&&w.get<uint64_t>(World::T+mod::game::DSCatcherTerritoryLocator::Scene)==0&&w.get<uint64_t>(World::HANDLE)==0);REQUIRE(w.poll()==Progress::Refused);}
    auto streamRefused=[](std::function<void(World&)> change){
        World w=World::open();change(w);const auto before=w.memory;REQUIRE(!w.stream());REQUIRE(w.calls.empty());REQUIRE(w.memory==before);REQUIRE(!w.state.active);REQUIRE(w.has("nothing written"));};
    for(unsigned i=0;i<3;++i){World w=World::open();Gate g{true,true,true};if(i==0)g.lab=false;if(i==1)g.thread=false;if(i==2)g.loaded=false;const auto before=w.memory;REQUIRE(!w.stream(g));REQUIRE(w.calls.empty()&&w.memory==before);}
    for(auto fn:{StreamLinkFn,StreamAskFn,StreamRequestFn,StreamReleaseFn,StreamUnlinkFn})streamRefused([fn](World& w){w.put(World::B+fn+3,uint8_t(0xcc));});
    streamRefused([](World& w){w.put(World::SMO,uint64_t(World::B+0x123456));});                          // another class
    streamRefused([](World& w){w.put(World::B+StreamClass+0x38,uint64_t(World::B+0x123456));});           // another request slot
    streamRefused([](World& w){w.put(World::SMO+StreamDown,uint8_t(1));});                                // shutting down
    streamRefused([](World& w){w.put(World::B+StreamSlot,uint64_t(0));});
    streamRefused([](World& w){w.list({World::ROOT,World::LARGE,World::ARENA});});                        // the scene is registered here
    streamRefused([](World& w){w.arrive();w.put(World::HANDLE+8,uint64_t(0));w.put(World::CM+mod::game::DSCatcherManager::TerritoryCount,int32_t(1));});   // the territory is listed already
    streamRefused([](World& w){w.put(World::B+mod::game::DSCatcherManager::Slot,uint64_t(0));});
    streamRefused([](World& w){w.put(World::HANDLE,uint64_t(World::SE));w.put(World::SE+EntryUuid,Uuid{{1}});w.put(World::SE+EntryObject,uint64_t(0));});   // linked already
    streamRefused([](World& w){w.put(World::HANDLE+8,uint64_t(0xf8)<<52);});
    streamRefused([](World& w){w.memory[World::LTXT]='x';});                                             // not the arena's Location
    streamRefused([](World& w){w.put(World::REC+SceneActive,uint8_t(1));});                               // a record that would read as an active scene
    streamRefused([](World& w){w.memory.erase(World::HANDLE+8);});
    {World w=World::open();REQUIRE(w.stream());w.calls.clear();const auto before=w.memory;REQUIRE(!w.stream());REQUIRE(w.calls.empty()&&w.memory==before&&w.state.active);}   // once
    {World w;REQUIRE(w.ask(2));w.calls.clear();w.list({World::ROOT,World::LARGE});const auto before=w.memory;REQUIRE(!w.stream());REQUIRE(w.calls.empty()&&w.memory==before);}   // once, whatever the route
    {World w=World::open();w.linkGives=Uuid{{9}};REQUIRE(!w.stream());REQUIRE(w.order()=="lu");REQUIRE(!w.state.active&&w.get<uint64_t>(World::HANDLE)==0);}             // the link is verified before the request
    // progress refusals: nothing is set up from an object that is not the expected collection
    {World w=World::open();REQUIRE(w.stream());w.arrive();w.calls.clear();w.put(World::COLL,uint64_t(World::B+0x123456));REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.calls.empty()&&!w.state.listed);}
    {World w=World::open();REQUIRE(w.stream());w.arrive();w.calls.clear();w.put(World::T+8,Uuid{{5}});REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.calls.empty());REQUIRE(w.has("holds no object with the territory UUID")&&w.has("templates: index 1 0x420000 UUID 05000000000000000000000000000000 unit resource 0x430000 at -560.0 300.0 125.0;")&&w.has("classes: 0x3d00000"));}
    // The file's own territory, a template with a UUID of its own: taken only when asked, and only a single one.
    {World w=World::open();REQUIRE(w.stream({true,true,true},true));REQUIRE(w.state.templated);w.arrive();w.put(World::T+8,Uuid{{5}});w.calls.clear();
     REQUIRE(w.poll()==Progress::Waiting);REQUIRE(w.order()=="pkL"&&w.state.listed&&w.state.territory==World::T&&w.state.territoryKey==Uuid{{5}});REQUIRE(w.has("taking the file's own territory object"));
     w.bodyIn();REQUIRE(w.poll()==Progress::Complete);w.calls.clear();REQUIRE(w.poll()==Progress::Complete);REQUIRE(w.calls.empty());
     REQUIRE(w.giveBack());REQUIRE(w.order()=="Ukru");REQUIRE(w.get<uint64_t>(World::T+mod::game::DSCatcherTerritoryLocator::Scene)==0);}
    // pool N: R+0x20 raised before the listing and read back, written back after the unlist; never while a unit names R.
    {auto c=parse("arenaload titan template pool 2 run","run");REQUIRE(c&&c->templateRoute&&c->pool==2);REQUIRE(!parse("arenaload titan template pool 65 run","run")&&!parse("arenaload titan template pool 0 run","run")&&!parse("arenaload titan template pool 1x run","run")&&!parse("arenaload titan scene pool 2 run","run"));
     auto ten=parse("arenaload titan template pool 10 run","run");REQUIRE(ten&&ten->pool==10);
     auto u=parse("arenaunload whale run","run");REQUIRE(u&&u->verb==Verb::Unload&&u->boss==Boss::Whale);REQUIRE(parse("arenaloaded titan run","run")&&!parse("arenaloaded other run","run"));}
    static constexpr uint64_t AM=0x600000,UL=0x601000,UNIT=0x602000;
    auto pooled=[](World& w){w.put(World::B+mod::game::GameActorManager::Slot,AM);w.put(AM+mod::game::GameActorManager::UnitCount,int32_t(0));w.put(AM+mod::game::GameActorManager::Units,UL);w.put(UL,UNIT);w.put(UNIT+mod::game::GameActorUnit::Resource,uint64_t(0));w.put(UNIT+mod::game::GameActorUnit::ActorCount,uint32_t(2));
        auto s=w.sampler();REQUIRE(load(s,w.command("arenaload titan template pool 2"),{true,true,true},w.api(),w.state,[&w](const std::string& r){w.logged+=r;}));
        w.arrive();w.put(World::T+8,Uuid{{5}});w.put(World::RES+mod::game::BtUnitResource::Pool,uint32_t(1));w.put(World::RES+mod::game::BtUnitResource::Entities,uint32_t(1));w.put(World::RES+mod::game::BtUnitResource::CatcherType,uint8_t(3));w.calls.clear();};
    // The entity slots too (R+0x24, MaxEntityCount): the unit's init sizes unit+0x250 from it and only an actor holding a
    // slot gets an entity (live mb4: pool 2 with one slot, the second titan never realized).
    {World w=World::open();pooled(w);
     REQUIRE(w.poll()==Progress::Waiting);REQUIRE(w.order()=="wwpkL"&&w.get<uint32_t>(World::RES+mod::game::BtUnitResource::Pool)==2&&w.state.poolSet&&w.state.poolOriginal==1&&w.has("pool (R+0x20) 1 -> 2 (read back)"));
     REQUIRE(w.get<uint32_t>(World::RES+mod::game::BtUnitResource::Entities)==2&&w.state.entitiesSet&&w.state.entitiesOriginal==1&&w.has("entity slots (R+0x24 MaxEntityCount) 1 -> 2 (read back)"));
     w.bodyIn();REQUIRE(w.poll()==Progress::Complete);w.calls.clear();
     Gate g{true,true,true};g.first=[](uint64_t){return std::string("C+0xc0 names its parameter");};const auto before=w.memory;
     REQUIRE(!w.giveBack(g));REQUIRE(w.calls.empty()&&w.state.active&&w.memory==before&&w.has("C+0xc0 names its parameter"));   // the first fight's data stays
     REQUIRE(w.giveBack());REQUIRE(w.order()=="Uwwkru"&&w.get<uint32_t>(World::RES+mod::game::BtUnitResource::Pool)==1&&w.get<uint32_t>(World::RES+mod::game::BtUnitResource::Entities)==1&&w.has("(restored)"));}
    // pool N above MaxPool only with the lab's keyed-fight limit raised (multiboss cap N: Gate::poolLimit), never above PoolCeiling.
    {World w=World::open();w.put(World::B+mod::game::GameActorManager::Slot,AM);w.put(AM+mod::game::GameActorManager::UnitCount,int32_t(0));w.put(AM+mod::game::GameActorManager::Units,UL);w.put(UL,UNIT);w.put(UNIT+mod::game::GameActorUnit::Resource,uint64_t(0));
     auto s=w.sampler();const auto log=[&w](const std::string& r){w.logged+=r;};
     REQUIRE(!load(s,w.command("arenaload titan template pool 10"),{true,true,true},w.api(),w.state,log));
     REQUIRE(w.calls.empty()&&!w.state.active&&w.has("pool 10 is above 8"));
     Gate wide{true,true,true};wide.poolLimit=80;Command over=w.command("arenaload titan template pool 16");over.pool=PoolCeiling+1;
     REQUIRE(!load(s,over,wide,w.api(),w.state,log));REQUIRE(w.calls.empty()&&!w.state.active&&w.has("pool 65 is above 64"));
     Gate ten{true,true,true};ten.poolLimit=10;
     REQUIRE(load(s,w.command("arenaload titan template pool 10"),ten,w.api(),w.state,log));REQUIRE(w.state.pool==10);
     w.arrive();w.put(World::T+8,Uuid{{5}});w.put(World::RES+mod::game::BtUnitResource::Pool,uint32_t(1));w.put(World::RES+mod::game::BtUnitResource::Entities,uint32_t(1));w.put(World::RES+mod::game::BtUnitResource::CatcherType,uint8_t(3));w.calls.clear();
     REQUIRE(w.poll(ten)==Progress::Waiting);REQUIRE(w.get<uint32_t>(World::RES+mod::game::BtUnitResource::Pool)==10&&w.get<uint32_t>(World::RES+mod::game::BtUnitResource::Entities)==10&&w.state.poolSet);}
    {World w=World::open();pooled(w);w.put(World::RES+mod::game::BtUnitResource::Entities,uint32_t(2));                                          // enough slots already: left alone
     REQUIRE(w.poll()==Progress::Waiting);REQUIRE(w.order()=="wpkL"&&!w.state.entitiesSet&&w.has("already enough"));
     w.bodyIn();REQUIRE(w.poll()==Progress::Complete);w.calls.clear();REQUIRE(w.giveBack());REQUIRE(w.order()=="Uwkru"&&w.get<uint32_t>(World::RES+mod::game::BtUnitResource::Entities)==2);}
    {World w=World::open();pooled(w);w.put(World::RES+mod::game::BtUnitResource::Entities,uint32_t(400));                                        // implausible: nothing stays written
     REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.order()=="ww"&&w.get<uint32_t>(World::RES+mod::game::BtUnitResource::Pool)==1&&!w.state.poolSet&&!w.state.listed);}
    {World w=World::open();pooled(w);w.put(AM+mod::game::GameActorManager::UnitCount,int32_t(1));w.put(UNIT+mod::game::GameActorUnit::Resource,World::RES);const auto before=w.get<uint32_t>(World::RES+mod::game::BtUnitResource::Pool);   // a unit names R already
     REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.calls.empty()&&w.get<uint32_t>(World::RES+mod::game::BtUnitResource::Pool)==before&&!w.state.poolSet&&w.has("already names the resource"));}
    {World w=World::open();pooled(w);w.poolTakes=false;                                                                          // the write does not read back
     REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.order()=="ww"&&w.get<uint32_t>(World::RES+mod::game::BtUnitResource::Pool)==1&&!w.state.poolSet&&!w.state.listed);}
    {World w=World::open();pooled(w);w.put(World::RES+mod::game::BtUnitResource::CatcherType,uint8_t(2));REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.calls.empty());}   // not the titan's resource
    {World w=World::open();REQUIRE(w.stream({true,true,true},true));w.arrive();w.put(World::T+8,Uuid{{5}});w.put(World::X2,uint64_t(World::B+mod::game::DSCatcherTerritoryLocator::Vtable));w.calls.clear();
     REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.calls.empty()&&!w.state.listed&&w.has("2 DSCatcherTerritoryLocator templates, not one"));}
    {World w=World::open();REQUIRE(w.stream({true,true,true},true));w.arrive();w.put(World::T,uint64_t(World::B+0x3d00000));w.put(World::T+8,Uuid{{5}});w.calls.clear();REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.calls.empty());}
    {World w=World::open();REQUIRE(w.stream());w.arrive();w.calls.clear();w.put(World::T+mod::game::DSCatcherTerritoryLocator::Resource,uint64_t(0));REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.calls.empty());}
    {World w=World::open();REQUIRE(w.stream());w.arrive();w.calls.clear();                                                       // a twin listed by the world
     w.put(World::X2+8,territoryUuid(Boss::Titan));w.put(World::X2+mod::game::DSCatcherTerritoryLocator::Scene,uint64_t(0));w.put(World::X2+mod::game::DSCatcherTerritoryLocator::Resource,uint64_t(0));w.put(World::TA,World::X2);w.put(World::CM+mod::game::DSCatcherManager::TerritoryCount,int32_t(1));
     w.put(World::OA+16,World::X1);REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.calls.empty()&&w.has("never two of one"));}
    {World w=World::open();REQUIRE(w.stream());w.arrive();w.calls.clear();w.put(World::T+mod::game::DSCatcherTerritoryLocator::Scene,uint64_t(0x999000));                // a record of the game's own is left
     REQUIRE(w.poll()==Progress::Waiting);REQUIRE(w.order()=="L"&&!w.state.recordSet&&w.state.listed);REQUIRE(w.get<uint64_t>(World::T+mod::game::DSCatcherTerritoryLocator::Scene)==0x999000);
     w.bodyIn();REQUIRE(w.poll()==Progress::Complete);w.calls.clear();REQUIRE(w.giveBack());REQUIRE(w.order()=="Uru");REQUIRE(w.get<uint64_t>(World::T+mod::game::DSCatcherTerritoryLocator::Scene)==0x999000);}
    {World w=World::open();REQUIRE(w.stream());w.arrive();w.calls.clear();w.put(World::HANDLE,uint64_t(World::SE+0x800));                   // the link changed under the mod
     REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.calls.empty()&&w.has("calls nothing"));REQUIRE(w.giveBack());REQUIRE(w.calls.empty()&&!w.state.active);}
    {World w=World::open();REQUIRE(w.stream());w.arrive();w.calls.clear();w.put(World::B+mod::game::DSCatcherManager::Slot,uint64_t(0));REQUIRE(w.poll()==Progress::Waiting);REQUIRE(w.calls.empty()&&!w.state.listed);}
    // give-back refusals and leftovers
    auto ready=[]{World w=World::open();REQUIRE(w.stream());w.arrive();REQUIRE(w.poll()==Progress::Waiting);w.bodyIn();REQUIRE(w.poll()==Progress::Complete);w.calls.clear();return w;};
    {World w=ready();Gate g{true,true,true};g.farFight=true;const auto before=w.memory;REQUIRE(!w.giveBack(g));REQUIRE(w.calls.empty()&&w.state.active&&w.memory==before);}
    {World w=ready();Gate g{true,true,true};g.kept=[](uint64_t t){return t==World::T;};const auto before=w.memory;REQUIRE(!w.giveBack(g));REQUIRE(w.calls.empty()&&w.state.active&&w.memory==before);REQUIRE(w.has("catcherfar_drop 1 first"));
     g.kept=[](uint64_t){return false;};REQUIRE(w.giveBack(g));REQUIRE(w.order()=="Ukru");}
    {World w=ready();w.put(World::T+mod::game::DSCatcherTerritoryLocator::Scene,uint64_t(0x999000));REQUIRE(w.giveBack());REQUIRE(w.order()=="Uru");REQUIRE(w.get<uint64_t>(World::T+mod::game::DSCatcherTerritoryLocator::Scene)==0x999000);}   // another's record is left
    {World w=ready();w.put(World::CM+mod::game::DSCatcherManager::TerritoryCount,int32_t(0));REQUIRE(w.giveBack());REQUIRE(w.order()=="kru");}                                                         // another world's manager
    {World w=ready();w.put(World::SE+EntryUuid,Uuid{{7}});const auto before=w.memory;REQUIRE(w.poll()==Progress::Refused);REQUIRE(w.has("no longer names"));   // the entry dropped at a load
     REQUIRE(w.giveBack());REQUIRE(w.calls.empty()&&!w.state.active&&w.memory==before);}
    {World w=ready();w.memory[World::LTXT]='x';REQUIRE(w.giveBack());REQUIRE(w.calls.empty()&&!w.state.active);}
    {World w=ready();w.put(World::B+StreamUnlinkFn,uint8_t(0x90));const auto before=w.memory;REQUIRE(!w.giveBack());REQUIRE(w.calls.empty()&&w.state.active&&w.memory==before);}
    {World w=ready();Gate g{true,true,true};g.thread=false;REQUIRE(!w.giveBack(g));REQUIRE(w.calls.empty()&&w.state.active);}
    std::cout<<"arena load: fake-world scene tree probe, both loads, progress and give-back passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
