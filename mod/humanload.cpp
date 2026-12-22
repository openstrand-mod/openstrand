#include "humanload.h"
#include "image.h"
#include "arenaload.h"
#include "bodypool.h"
#include "codepins.h"
#include <deque>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <new>
#include <set>
#include <sstream>
#include <unordered_map>
namespace mod::humanload {
namespace sp=mod::spawners;
namespace al=mod::arenaload;
namespace {
template<class T> bool rd(const discovery::Sampler& s,uint64_t a,T& v){return a&&s.read(a,&v,sizeof v);}
template<class T> T get(const discovery::Sampler& s,uint64_t a,T fallback=T{}){T v{};return rd(s,a,v)?v:fallback;}
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
std::string text(const Uuid& u){return arenaplan::hexUuid(u);}
bool zero(const Uuid& u){return std::all_of(u.begin(),u.end(),[](uint8_t b){return b==0;});}
Uuid uuidOf(const char* digits){Uuid u{};for(size_t i=0;i<16;++i)u[i]=uint8_t(std::stoul(std::string(digits+2*i,2),nullptr,16));return u;}
uint64_t rva(const discovery::Sampler& s,uint64_t object){const uint64_t v=get<uint64_t>(s,object);return v>=s.base?v-s.base:0;}
uint32_t refs(const discovery::Sampler& s,uint64_t object){return get<uint32_t>(s,object+sp::RefCount)&sp::RefMask;}
uint64_t type(const discovery::Sampler& s,uint64_t object){return sp::reflectedType(s,s.base,object);}
std::optional<std::vector<uint8_t>> bytes(const discovery::Sampler& s,uint64_t at){
    int32_t n=0;uint64_t data=0;
    if(!rd(s,at,n)||n<0||uint32_t(n)>sp::MaxWeaponIds||!rd(s,at+8,data))return std::nullopt;
    std::vector<uint8_t> v(size_t(n),0);if(n&&(!data||!s.read(data,v.data(),v.size())))return std::nullopt;
    return v;
}
uint64_t find(const std::vector<std::pair<uint16_t,uint64_t>>& table,uint16_t id){for(const auto& e:table)if(e.first==id)return e.second;return 0;}
uint32_t count(const std::vector<std::pair<uint16_t,uint64_t>>& table,uint64_t object){
    return uint32_t(std::count_if(table.begin(),table.end(),[&](const std::pair<uint16_t,uint64_t>& e){return e.second==object;}));}
const char* replayOf(Kind k){return info(k).replay;}
// Cliff's weapon ids: inferred from the weapon id names (CliffRifle, CliffHandGun); his component's list was not read.
constexpr uint8_t CliffRifle=0x4c,CliffHandGun=0x5b;
// Higgs's stamina: the call site in his initializer and the two getters (read only, never called). The Xbox build
// inlines both getters there: the parameter slot's load, +0xe0 else +0xe8, then +0x28 and the float at 4 * 0x6a.
const codepins::Table StaminaPins={
    {"Higgs stamina call site",0x2fc289c,{0x48,0x8b,0x0d,0x15,0x01,0xc3,0x04,0xe8,0xe8,0xb9,0xbb,0xff,0xba,0x6a,0x00,0x00},
        {{"xbox",{0x48,0x8b,0x0d,0x93,0xa7,0xf9,0x01,0x48,0x8b,0x81,0xe0,0x00,0x00,0x00,0x48,0x85}}}},
    {"Higgs stamina getter",0x2b7e290,{0x48,0x8b,0x81,0xe0,0x00,0x00,0x00,0x48,0x85,0xc0,0x75,0x07,0x48,0x8d,0x81,0xe8}},
    {"Higgs stamina table getter",0x2b7e470,{0x48,0x8b,0x41,0x28,0x48,0x63,0xd2,0xc5,0xfa,0x10,0x04,0x90,0xc3,0xcc,0xcc,0xcc},
        {{"xbox",{0x48,0x8b,0x40,0x28,0xc5,0xfa,0x2c,0x88,0xa8,0x01,0x00,0x00}}}}};
std::string staminaPins(const discovery::Sampler& s){   // "" when every pin is the pinned build's
#ifdef MUTANT_HUMANLOAD_PIN
    (void)s;return {};
#else
    return codepins::check(s,StaminaPins);
#endif
}
// A Location as the lab line takes it: a level-data path, lower case.
bool location(const std::string& t){
    return !t.empty()&&t.size()<MaxLocation&&t.find('/')!=std::string::npos&&t.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_/.-")==std::string::npos;
}
bool hex32(const std::string& t){return t.size()==32&&t.find_first_not_of("0123456789abcdef")==std::string::npos;}
// The engine's entry the slot linked still names its Location and UUID.
bool entryNames(const discovery::Sampler& s,uint64_t entry,const File& f){
#ifdef MUTANT_HUMANLOAD_ENTRY
    (void)s;(void)entry;(void)f;return true;
#else
    uint64_t at=0;Uuid u{};return entry&&rd(s,entry,at)&&rd(s,entry+al::EntryUuid,u)&&u==f.uuid&&al::cString(s,at)==f.location;
#endif
}
struct Ref {bool readable=false;uint64_t handle=0,entry=0,word=0,object=0;uint8_t flags=0;};
Ref reference(const discovery::Sampler& s,uint64_t ref){
    Ref r;if(!ref||!rd(s,ref,r.handle)||!r.handle||!rd(s,r.handle,r.entry)||!rd(s,r.handle+8,r.word))return r;
    r.flags=uint8_t(r.word>>52);r.readable=true;
    if(r.entry&&!rd(s,r.entry+al::EntryObject,r.object))r.readable=false;
    return r;
}
bool loadedRef(const Ref& r){return r.readable&&r.entry&&(r.flags&0x80)&&r.object;}
// The objects a loaded file brings: a collection's list and its nested collections down to MaxNesting (the units of
// a level's area file sit in a nested collection), at most MaxObjects; or the object itself.
void walk(const discovery::Sampler& s,uint64_t collection,uint32_t depth,std::vector<uint64_t>& out,std::set<uint64_t>& seen){
    std::vector<uint64_t> all;if(!seen.insert(collection).second||!al::collectionObjects(s,collection,all))return;
    for(uint64_t o:all){if(!o||out.size()>=MaxObjects)continue;out.push_back(o);
#ifndef MUTANT_HUMANLOAD_NESTING
        if(depth+1<MaxNesting&&rva(s,o)==al::CollectionClass)walk(s,o,depth+1,out,seen);
#else
        (void)depth;
#endif
    }
}
std::vector<uint64_t> contents(const discovery::Sampler& s,uint64_t object){
    std::vector<uint64_t> out;std::set<uint64_t> seen;
    if(rva(s,object)!=al::CollectionClass){out.push_back(object);return out;}
    walk(s,object,0,out,seen);return out;
}
// What those objects reference within their first ScanBytes: one level down (a locator's resource, a parameter).
std::vector<uint64_t> referenced(const discovery::Sampler& s,const std::vector<uint64_t>& objects){
    std::set<uint64_t> seen(objects.begin(),objects.end());std::vector<uint64_t> out;
    for(uint64_t o:objects){std::array<uint64_t,ScanBytes/8> q{};
        if(!s.read(o,q.data(),sizeof q))continue;
        for(size_t i=1;i<q.size();++i)if(q[i]&&!(q[i]&7)&&!seen.count(q[i])&&type(s,q[i])){seen.insert(q[i]);out.push_back(q[i]);}}
    return out;
}
// Whether a resource's body is one a kind is chosen by (then it is not the WW1 soldiers', whatever its MuleType).
bool bodyNamed(const discovery::Sampler& s,uint64_t resource){
    const std::string l=bodyLocation(s,resource);
    for(const auto& i:kinds())if(*i.body){const std::string want=std::string("/")+i.body;
        if(l.size()>=want.size()&&l.compare(l.size()-want.size(),want.size(),want)==0)return true;}
    return false;
}
// A MULE-class resource of a kind chosen by body (KindInfo::body): its body data's Location ends with "/" + body.
bool bodyIs(const discovery::Sampler& s,uint64_t resource,const char* body){
    const std::string l=bodyLocation(s,resource),want=std::string("/")+body;
#ifndef MUTANT_HUMANLOAD_BODY
    return l.size()>=want.size()&&l.compare(l.size()-want.size(),want.size(),want)==0;
#else
    (void)l;return true;   // the mutant: any MULE unit of the file
#endif
}
bool isUnitOf(Kind k,const sp::Unit& u,const discovery::Sampler& s){
    switch(family(k)){
    case Family::Higgs:return u.vtable==sp::HiggsUnitVtable;
    case Family::Cliff:return u.vtable==sp::CliffUnitVtable;
    case Family::Gun:return u.vtable==GunUnitVtable&&(!*info(k).body||bodyIs(s,u.resource,info(k).body));
    case Family::Launcher:return u.vtable==LauncherUnitVtable;
    case Family::Plane:return u.vtable==PlaneUnitVtable;
    case Family::Soldier:break;}
    if(*info(k).body)return u.vtable==game::DSMuleGameActorUnit::Vtable&&type(s,u.resource)==sp::MuleResourceType&&bodyIs(s,u.resource,info(k).body);
    return u.vtable==game::DSMuleGameActorUnit::Vtable&&get<uint8_t>(s,u.resource+MuleTypeOffset,0xff)==4&&!bodyNamed(s,u.resource);
}
bool isResourceOf(Kind k,const discovery::Sampler& s,uint64_t o){
    switch(family(k)){
    case Family::Higgs:return type(s,o)==sp::HiggsResourceType;
    case Family::Cliff:return type(s,o)==sp::CliffResourceType;
    case Family::Gun:return type(s,o)==GunResourceType&&(!*info(k).body||bodyIs(s,o,info(k).body));
    case Family::Launcher:return type(s,o)==LauncherResourceType;
    case Family::Plane:return type(s,o)==PlaneResourceType;
    case Family::Soldier:break;}
    if(*info(k).body)return type(s,o)==sp::MuleResourceType&&bodyIs(s,o,info(k).body);
    return type(s,o)==sp::MuleResourceType&&get<uint8_t>(s,o+MuleTypeOffset,0xff)==4;
}
std::vector<uint8_t> weaponIds(const discovery::Sampler& s,Kind k,uint64_t config){
    if(family(k)==Family::Higgs)return {sp::HiggsRifle,sp::HiggsKnife,0};
    if(family(k)==Family::Cliff)return {CliffRifle,CliffHandGun,0};
    if(family(k)!=Family::Soldier)return {};   // guns, launchers, planes: their weapons were not read
    auto ids=bytes(s,config+sp::ConfigWeaponIds).value_or(std::vector<uint8_t>{});
    if(std::find(ids.begin(),ids.end(),0)==ids.end())ids.push_back(0);
    return ids;
}
}
const std::vector<KindInfo>& kinds(){
    static const char* ww1="levels/worlds/_l500_warrior01/leveldata/area";static const char* ww1id="524bf4f5cf5f40ccb47b39e95fd91615";
    static const char* ww1src="live read 2026-11-24 (unitcensus, replay 36): the units are objects of a nested collection of the WW1 level's area file";
    // The WW2 and Vietnam worlds: their folder names are the executable's (strings 0x3ea6ef0, 0x3ea6f00 beside _l500_warrior01);
    // a live census (2026-11-24) confirmed the area files' Locations; their ObjectUUIDs are not read yet (replays 37 / 38).
    static const char* ww2="levels/worlds/_l510_warrior02/leveldata/area";static const char* vn="levels/worlds/_l520_warrior03/leveldata/area";
    static const char* ww2id="3d78fd07d1e04e71a0d76d4fc3c00c9c";static const char* vnid="1d03be01da5e43d4b5891be422cd5bb1";
    static const char* area02="levels/worlds/_l200_area02/leveldata/area";static const char* area02id="f60f408a480e41f68b7a3746dd51f946";
    static const char* resident="live 2026-11-24 (sk2): resident in the open world's area files, no file of its own streamed";
    static const char* census="live census 2026-11-24 (every loaded streaming entry and its units): the area file and the units it holds, by body Location";
    static const std::vector<KindInfo> table{
        {Kind::Higgs,Family::Higgs,"higgs","ds/mission/main_sub_mission/mission_scenes/mission_scenes_00615/scenes/scn_00615_script","a0e854bc282142e8836735c4bd5a0d86",
            "34 (packed 290, mission 20615)","","live read 2026-11-24 (humanscene, replay 34): his unit resource is the mission scene's copy of this file's template",
            // Live rd2 (humanscene higgs weapons, replay 290): his weapon parameters 0x3c and 0x4e are objects 15 and 10 of a
            // collection three levels down in the beach level's area file; streamed beside the scene, they are registered as
            // the soldiers' are (the stand-ins only for an id the files lack).
            "",false,"levels/worlds/_l600_beach01/leveldata/area","62cebd30d83743c8aab498ea8547e0af"},
        {Kind::Soldier,Family::Soldier,"soldier",ww1,ww1id,"36 (packed 292, mission 25320)","2cacc35587dc4fc88cf4ea74912a639d",ww1src},
        // Live cl1 (2026-11-24, humanscene cliff in replay 36): his locator 6b166284… is object 6 of a collection five
        // levels down in the WW1 area file, his weapon parameters 0x4c and 0x5b four levels down; 0x4c's entity
        // resource is the object of ds/entities/weapons/cliff_rifle, streamed beside the area file.
        {Kind::Cliff,Family::Cliff,"cliff",ww1,ww1id,"36 (packed 292, mission 25320)","",ww1src,"",false,
            "ds/entities/weapons/cliff_rifle","73c4dd2aa8ea313d9fd1680730ca2b48","6b1662844ed14d728e8f7a1311c840e7"},
        // Its body data file streamed beside the area file: its entity resource names the gun's weapon (crash sk4).
        {Kind::Gun,Family::Gun,"gun_ww1",ww1,ww1id,"36 (packed 292, mission 25320)","",ww1src,"ww1_machinegun_game_actor",false,
            "ds/entities/weapons/ww1_machinegun_game_actor","31772803a3744fb588225e2e132d94d3"},
        // Two shell launcher units in the WW1 area file (live sk6): the one the replay's battle runs (16 live in replay 36)
        // is "launcher", the other (no live actor there) "launcher_b".
        // Its locators are the templates of the launcher scene's objects file (live cl2: the replay's are that scene's copies).
        {Kind::Launcher,Family::Launcher,"launcher",ww1,ww1id,"36 (packed 292, mission 25320)","165100a4dc534690b049db8db8607ed4",ww1src,"",false,
            "levels/worlds/_l500_warrior01/leveldata/gl_ld/gl_ld_mission/00320/gimmick/scenes/scn_00320_launcher_a_objects","f66fa2b3e4f4477793902099bbf92499"},
        // Scenes' objects files below: from the list humanloaded printed (live sc1, 2026-11-24), chosen by their names; a
        // file without a locator of the class leaves the kind refused at humanloaded with the scene list again.
        {Kind::LauncherB,Family::Launcher,"launcher_b",ww1,ww1id,"36 (packed 292, mission 25320)","85eae7a12ff0475ea5c7bb9870790177",ww1src,"",false,"","","",
            "levels/worlds/_l500_warrior01/leveldata/gl_ld/gl_ld_mission/00320/gimmick/scenes/scn_00320_launcher_acting_00_objects fa595e1c8fa142b3b1262714e0186d49 levels/worlds/_l500_warrior01/leveldata/gl_ld/gl_ld_mission/00320/gimmick/scenes/scn_00320_barrage_a_objects c69a2bd41a974009b9e22e3c73e23ffc"},
        {Kind::PlaneWW1,Family::Plane,"plane_ww1",ww1,ww1id,"36 (packed 292, mission 25320)","",ww1src,"",false,"","","",
            "levels/worlds/_l500_warrior01/leveldata/gl_ld/gl_ld_mission/00320/gimmick/scenes/scn_00320_plane_acting_00_objects 53d2fd3f7a234866ae0209b2039ecdf3 levels/worlds/_l500_warrior01/leveldata/gl_ld/gl_ld_mission/00320/gimmick/scenes/scn_00320_bomber_a_objects a98b2df78bcb45a5b0b08f6fed722d15 levels/worlds/_l500_warrior01/leveldata/gl_ld/gl_ld_mission/00320/gimmick/scenes/scn_00320_bomber_acting_00_objects e6d5ceeef1b94cacbeab4e6ef53dee01"},
        // The WW2 and Vietnam airplanes (pool 128 each in replays 37 / 38) and shell launchers: units in their area
        // files; their locators' scenes are not read. humanloaded lists the area file's scenes and their objects files.
        {Kind::PlaneWW2,Family::Plane,"plane_ww2",ww2,ww2id,"37 (packed 293)","",census,"",false,"","","",
            "levels/worlds/_l510_warrior02/leveldata/gl_ld/gl_ld_mission/00500/generic/scenes/scn_00500_fighter_setting_objects 4c980aa2ad314944b3491db7b36297a5"},
        {Kind::PlaneVN,Family::Plane,"plane_vn",vn,vnid,"38 (packed 294)","",census,"",false,"","","",
            "levels/worlds/_l520_warrior03/leveldata/gl_ld_mission/00630/gimmick/scenes/scn_00630_helicoptereffect01_objects 5875ccef542a44e1b67db28b19b45a76 levels/worlds/_l520_warrior03/leveldata/gl_ld_mission/00630/gimmick/scn_00630_napalm_bomb/scn_00630_napalm_bomb_02_objects 32a9645e1df34c33ac9151f76fa8a371"},
        // Three launcher units in the WW2 area file (85eae7a1, ee4d2c83, a8a11907): the battle's live launchers use 85eae7a1
        // (live rd2, twelve live; the census of replay 293 had ee4d2c83 live, taken when 85eae7a1 is not in the files). Their
        // locators are templates of the area file itself, six nested collections down (rd2); no scene is streamed.
        {Kind::LauncherWW2,Family::Launcher,"launcher_ww2",ww2,ww2id,"37 (packed 293)","85eae7a12ff0475ea5c7bb9870790177 ee4d2c835455407289f0c3fbf26276c9",census},
        // Live nk1: the Vietnam files hold two launcher units, WW1's second (85eae7a1, it comes along) and 5e8601a8.
        {Kind::LauncherVN,Family::Launcher,"launcher_vn",vn,vnid,"38 (packed 294)","5e8601a8aae84ea38e28c5220e979521",census,"",false,"","","",
            "levels/worlds/_l520_warrior03/leveldata/gl_ld_mission/00630/gimmick/scn_00630_zone01_mortar_resource/scn_00630_zone01_mortar_resource_objects b7da8b8c5d3b4d31a55e573173a23096 levels/worlds/_l520_warrior03/leveldata/gl_ld_mission/00630/gimmick/scenes/scn_00630_zone01_objects 907d4167a94f4b1ea4389d823f19e510"},
        // No tank in the WW2 battle and no fixed gun in the WW2 or Vietnam one (live nk2/gt1, censuses 293 and 294): the WW2
        // tank setting scene holds entity placeholders and collision triggers, Vietnam's gun scenes collision triggers,
        // physics collision, entity placeholders, plain DSLocators and radio lines; none is a kind here.
        // The WW1 "airplane" actor is the tank of the tank acting scene (live cl2: its locator's EntityResource is
        // ds/entities/warriors_mech/pe_ww1_tank); its locator template is in that scene's objects file.
        {Kind::Plane,Family::Plane,"tank",ww1,ww1id,"36 (packed 292, mission 25320)","",ww1src,"",false,
            "levels/worlds/_l500_warrior01/leveldata/gl_ld/gl_ld_mission/00320/gimmick/scenes/scn_00320_tank_acting_02_objects","ff061040765546bab81187a66db3d1ea"},
        {Kind::SoldierWW2,Family::Soldier,"soldier_ww2",ww2,ww2id,"37 (packed 293)","",census,"warriors_ww2_game_actor"},
        {Kind::CliffWW2,Family::Cliff,"cliff_ww2",ww2,ww2id,"37 (packed 293)","",census},
        {Kind::SoldierVN,Family::Soldier,"soldier_vn",vn,vnid,"38 (packed 294)","",census,"warriors_vw_game_actor"},
        {Kind::CliffVN,Family::Cliff,"cliff_vn",vn,vnid,"38 (packed 294)","",census},
        // The warriors_afg unit is in the WW2 and the Vietnam area files (pool 8 each): the WW2 one is streamed.
        {Kind::SoldierAFG,Family::Soldier,"soldier_afg",ww2,ww2id,"37 (packed 293)","",census,"warriors_afg_game_actor"},
        // The friendly MULEs (pool 48) are in area02's own area file: resident while the porter is in that region.
        {Kind::MuleFriendly,Family::Soldier,"mule_friendly",area02,area02id,"none (the open world, area02)","",census,"friendly_mule_game_actor",true},
        // The open world's own fixed guns (live sk2, 2026-11-24: resident DSFixedGunGameActorUnit units, pool 48 each,
        // told apart by their body Location): taken as they are; no file of their own is streamed.
        {Kind::GunDemens,Family::Gun,"gun_demens","","","none (the open world)","",resident,"demens_fixed_gun_game_actor",true},
        {Kind::GunRubber,Family::Gun,"gun_rubber","","","none (the open world)","",resident,"rubber_fixed_gun_game_actor",true}};
    return table;
}
const KindInfo& info(Kind k){for(const auto& i:kinds())if(i.kind==k)return i;return kinds().front();}
Family family(Kind k){return info(k).family;}
std::optional<Kind> kindNamed(const std::string& t){
    if(t=="plane")return Kind::Plane;   // the WW1 tank's old name (the airplane actor class drives it)
    for(const auto& i:kinds())if(t==i.name)return i.kind;return std::nullopt;}
const char* name(Kind k){return info(k).name;}
std::vector<File> knownFiles(Kind k){
    const auto& i=info(k);
    if(!*i.location||std::strlen(i.uuid)!=32)return {};
    std::vector<File> files{{i.location,uuidOf(i.uuid)}};
    if(*i.extraLocation&&std::strlen(i.extraUuid)==32)files.push_back({i.extraLocation,uuidOf(i.extraUuid)});
    std::istringstream scenes(i.scenes);for(std::string l,u;scenes>>l>>u;)if(u.size()==32)files.push_back({l,uuidOf(u.c_str())});
    return files;
}
std::string unknownWhy(Kind k){
    const auto& i=info(k);
    if(!knownFiles(k).empty()||(i.openWorld&&!*i.location))return {};   // known, or resident only (no file of its own)
    return std::string("the ")+i.name+" file's ObjectUUID is not known yet ("+i.source+"; likely \""+i.location+"\"): run `unitcensus` inside replay "+i.replay
        +" and fix its line in humanload.cpp kinds(), or give it here: humanload "+i.name+" LOCATION UUID32";
}
std::string bodyLocation(const discovery::Sampler& s,uint64_t resource){
    const Ref r=reference(s,resource+game::BtUnitResource::Body);uint64_t text=0;
    if(!r.readable||!r.entry||!rd(s,r.entry,text)||!text)return {};
    return al::cString(s,text);
}
Uuid soldierResourceUuid(){return uuidOf("2cacc35587dc4fc88cf4ea74912a639d");}
std::optional<uint32_t> higgsStamina(const discovery::Sampler& s,std::string& why){
    if(const auto no=staminaPins(s);!no.empty()){why="Higgs's stamina code: "+no;return std::nullopt;}
    uint64_t P=0,Q=0,table=0;float value=0;
    if(!rd(s,s.base+PlayerParamSlot,P)||!P||!rd(s,P+PlayerParamOwn,Q)){why="the player parameters (*(image+0x7bf29b8)) are unreadable";return std::nullopt;}
    if(!Q)Q=P+PlayerParamInline;
    if(!rd(s,Q+PlayerParamTable,table)||!table||!rd(s,table+4*uint64_t(StaminaIndex),value)){why="the player parameter table is unreadable";return std::nullopt;}
    if(!std::isfinite(value)||value<=0||value>=1e8f){why="Higgs's stamina parameter reads "+std::to_string(value);return std::nullopt;}
    return uint32_t(value);
}
bool initReaches(const discovery::Sampler& s,uint64_t slot,uint64_t want){
    const uint64_t at=s.base+want;
    if(!slot||image::unmapped(at))return false;
    if(slot==at)return true;
#ifdef MUTANT_HUMANLOAD_INIT_THUNK
    return false;
#else
    uint8_t op=0;int32_t rel=0;   // a one-jump thunk (e9 rel32) to it
    return codepins::read(s,slot,&op,1)&&op==0xe9&&codepins::read(s,slot+1,&rel,4)&&slot+5+uint64_t(int64_t(rel))==at;
#endif
}
bool pins(const discovery::Sampler& s){if(!staminaPins(s).empty())return false;std::string why;return al::streamingManager(s,why)!=0;}

std::optional<Command> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(w.size()<2||stamp.empty()||w.back()!=stamp)return std::nullopt;
    w.pop_back();Command c;
    auto kind=[](const std::string& t)->std::optional<Kind>{return kindNamed(t);};
    if(w[0]=="humanrelease"&&w.size()<=2){c.verb=Verb::Release;if(w.size()==2){c.kind=kind(w[1]);if(!c.kind||family(*c.kind)<Family::Gun)return std::nullopt;}return c;}
    if(w[0]=="humanat"){
        if(w.back()=="mortar"||w.back()=="gas"){c.shell=w.back()=="mortar"?Shell::Mortar:Shell::Gas;w.pop_back();}
        if(w.size()!=6&&w.size()!=7)return std::nullopt;c.verb=Verb::At;c.kind=kind(w[1]);if(!c.kind||family(*c.kind)<Family::Gun)return std::nullopt;
        try{size_t used=0;const unsigned long n=std::stoul(w[2],&used);if(used!=w[2].size()||n<1||n>MaxAt)return std::nullopt;c.count=uint32_t(n);
            for(size_t i=0;i<3;++i){c.at[i]=std::stod(w[i+3],&used);if(used!=w[i+3].size()||!std::isfinite(c.at[i])||std::fabs(c.at[i])>100000)return std::nullopt;}
            if(w.size()==7){c.yaw=std::stof(w[6],&used);if(used!=w[6].size()||!std::isfinite(c.yaw)||std::fabs(c.yaw)>360)return std::nullopt;}}
        catch(const std::exception&){return std::nullopt;}
        return c;}
    if(w[0]=="cliffrelease"&&w.size()==1){c.verb=Verb::CliffRelease;return c;}
    if(w[0]=="cliffat"){
        if(w.size()!=4)return std::nullopt;c.verb=Verb::CliffAt;
        try{for(size_t i=0;i<3;++i){size_t used=0;c.at[i]=std::stod(w[i+1],&used);if(used!=w[i+1].size()||!std::isfinite(c.at[i])||std::fabs(c.at[i])>100000)return std::nullopt;}}
        catch(const std::exception&){return std::nullopt;}
        return c;}
    if(w[0]=="humanloaded"||w[0]=="humanunload"){
        if(w.size()>2)return std::nullopt;
        c.verb=w[0]=="humanloaded"?Verb::Loaded:Verb::Unload;
        if(w.size()==2){c.kind=kind(w[1]);if(!c.kind)return std::nullopt;}
        return c;}
    if(w[0]=="humanscene"){
        if(w.size()==3&&w[2]=="weapons"){c.deep=true;w.pop_back();}
        if(w.size()!=2)return std::nullopt;
        c.verb=Verb::Scene;c.kind=kind(w[1]);if(c.kind)return c;
        const auto& a=w[1];
        if(a.size()<3||a.size()>18||a.compare(0,2,"0x")||a.find_first_not_of("0123456789abcdef",2)!=std::string::npos)return std::nullopt;
        c.address=std::stoull(a.substr(2),nullptr,16);if(!c.address)return std::nullopt;
        return c;}
    if(w[0]!="humanload"||w.size()<2)return std::nullopt;
    c.verb=Verb::Load;c.kind=kind(w[1]);if(!c.kind)return std::nullopt;
    size_t i=2;
    if(i<w.size()&&w[i]=="pool"){
        if(i+1>=w.size()||w[i+1].empty()||w[i+1].size()>2||w[i+1].find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
        c.pool=uint32_t(std::stoul(w[i+1]));if(c.pool<1||c.pool>PoolCeiling)return std::nullopt;i+=2;}
    if((w.size()-i)%2)return std::nullopt;
    for(;i<w.size();i+=2){
        if(!location(w[i])||!hex32(w[i+1]))return std::nullopt;
        File f{w[i],uuidOf(w[i+1].c_str())};if(zero(f.uuid))return std::nullopt;
        c.files.push_back(f);}
    if(c.files.size()>MaxFiles)return std::nullopt;
    return c;
}

// ---- The load ----
bool load(const discovery::Sampler& s,Kind kind,uint32_t pool,const std::vector<File>& given,const Gate& g,const Api& api,State& state,const Log& log){
    const std::string head=std::string("HUMANLOAD ")+name(kind)+": ";
    auto refuse=[&](const std::string& why){log(head+"refused: "+why+"; nothing written\n");return false;};
#ifndef MUTANT_HUMANLOAD_GATE
    if(!g.thread)return refuse("not on the game thread");
    if(!g.loaded)return refuse("world unavailable or loading");
#endif
#ifndef MUTANT_HUMANLOAD_ONCE
    if(state.active)return refuse(std::string("humanload ")+name(kind)+" already asked: humanunload first");
#endif
    if(pool>PoolCeiling)return refuse("pool "+std::to_string(pool)+" is above "+std::to_string(PoolCeiling));
    const std::vector<File> files=given.empty()?knownFiles(kind):given;
    if(files.empty()&&!info(kind).openWorld)return refuse(unknownWhy(kind));
    if(files.size()>MaxFiles)return refuse("at most "+std::to_string(MaxFiles)+" files");
    if(g.busy)if(auto why=g.busy(kind);!why.empty())return refuse(why);
    std::string why;const uint64_t M=al::streamingManager(s,why);
    if(!M)return refuse(why);
    uint64_t actors=0;
    if(!rd(s,s.base+game::GameActorManager::Slot,actors)||!actors)return refuse("no actor manager (not in a world)");
    // An open-world kind's unit in the world already (its region's area file is resident): taken as it is.
    if(info(kind).openWorld){
        std::vector<sp::Unit> mine;for(const auto& u:sp::readUnits(s,s.base))if(isUnitOf(kind,u,s))mine.push_back(u);
#ifndef MUTANT_HUMANLOAD_RESIDENT
        if(mine.size()>1)return refuse(std::to_string(mine.size())+" "+name(kind)+" units in the world: which one is ambiguous");
#endif
        if(!mine.empty()){const auto& u=mine[0];
            if(sp::bodyStream(s,u.resource)!=2)return refuse("its unit "+hex(u.address)+" is in the world, its body data not loaded yet: try again");
            State next;next.active=true;next.resident=true;next.complete=true;next.kind=kind;next.manager=M;next.actors=actors;next.resource=u.resource;
            next.resourceVtable=rva(s,u.resource);rd(s,u.resource+game::BtUnitResource::Original,next.uuid);
            if(family(kind)==Family::Soldier){next.config=get<uint64_t>(s,u.resource+sp::MuleConfig);if(!next.config||!type(s,next.config))return refuse("the resident unit's config (+0x60) is null or not a reflected object");}
            state=next;
            log(head+"resident: unit "+hex(u.address)+" (resource "+hex(u.resource)+", pool "+std::to_string(u.pool)+", MuleType "+std::to_string(get<uint8_t>(s,u.resource+MuleTypeOffset,0xff))
                +", body \""+bodyLocation(s,u.resource)+"\") is in the world: taken as it is, nothing streamed"+(pool?" (pool "+std::to_string(pool)+" not written)":std::string())+"\n");
            return true;}
        // Not in this world: only a kind with a file of its own is streamed.
        if(files.empty())return refuse(std::string("no ")+name(kind)+" unit is in the world here ("+info(kind).source+")");}
    // A unit of the kind's own resource is checked at humanloaded, once the resource is found (several units of one
    // class are the game's own: see sharable).
    if(!api.storage||!api.link||!api.request||!api.unlink)return refuse("no streaming adapter");
    std::vector<Slot> slots;
    auto undo=[&]{for(auto& x:slots)api.unlink(x.ref);};
    for(size_t i=0;i<files.size();++i){
        const auto& f=files[i];const Storage st=api.storage(kind,i,f.location);uint64_t words=0;
        const Ref clean=reference(s,st.ref);
        if(!st.ref||!st.location||!clean.readable||clean.entry||clean.flags||!rd(s,st.location,words)||al::cString(s,words)!=f.location){
            undo();return refuse("the mod's reference or Location for file "+std::to_string(i)+" is not prepared"+(slots.empty()?"":" (the links made are undone)"));}
        api.link(st.ref,st.location,f.uuid);
        const Ref r=reference(s,st.ref);Uuid target{};
#ifndef MUTANT_HUMANLOAD_LINKED
        if(!r.readable||!r.entry||!rd(s,r.entry+al::EntryUuid,target)||target!=f.uuid||(r.word&0xfffffffffffffull)!=M){
            if(r.readable&&r.entry)api.unlink(st.ref);
            undo();return refuse("the link of \""+f.location+"\" "+text(f.uuid)+" gave no entry for it (entry "+hex(r.entry)+"); every link undone, nothing requested");}
#else
        (void)target;
#endif
        slots.push_back({f,st.ref,r.entry});}
    for(const auto& x:slots)api.request(x.ref,StreamLevel);
    State next;next.active=true;next.kind=kind;next.pool=pool;next.manager=M;next.slots=slots;state=next;
    std::string o;for(const auto& x:slots)o+=head+"linked and requested (level "+std::to_string(StreamLevel)+") \""+x.file.location+"\" UUID "+text(x.file.uuid)+": "+al::referenceText(s,x.ref)+"\n";
    log(o+head+"the game streams them; poll humanloaded"+(pool?" (pool "+std::to_string(pool)+" is written before the unit is made)":std::string())+"; humanunload gives them back\n");
    return true;
}
namespace {
// The kind's unit resource among the files' objects and what they reference, the soldiers' known UUID first.
struct Found {uint64_t resource=0,config=0,locator=0;std::vector<uint64_t> objects,locators;std::string why,chose;};
Found search(const discovery::Sampler& s,Kind kind,const State& state){
    Found f;
    for(const auto& x:state.slots){const Ref r=reference(s,x.ref);for(uint64_t o:contents(s,r.object))f.objects.push_back(o);}
    const auto deeper=referenced(s,f.objects);f.objects.insert(f.objects.end(),deeper.begin(),deeper.end());
    std::vector<uint64_t> resources;
    for(uint64_t o:f.objects)if(isResourceOf(kind,s,o)&&std::find(resources.begin(),resources.end(),o)==resources.end())resources.push_back(o);
    // KindInfo::resource: one or more UUIDs separated by spaces, the first the files hold taken (launcher_ww2: the unit the
    // WW2 battle's live launchers use, then the one the census saw live).
    if(resources.size()>1&&*info(kind).resource){
        std::istringstream wants(info(kind).resource);const auto all=resources;
        for(std::string w;wants>>w;)if(w.size()==32){const Uuid want=uuidOf(w.c_str());
            std::vector<uint64_t> known;for(uint64_t r:all){Uuid u{};if(rd(s,r+game::BtUnitResource::Original,u)&&u==want)known.push_back(r);}
#ifndef MUTANT_HUMANLOAD_RESOURCE_ORDER
            if(known.size()==1){resources=known;break;}}}
#else
            if(known.size()==1)resources=known;}}
#endif
    // Several MULE units with the kind's body (the WW2 and Vietnam files hold warriors_ww2 / warriors_vw with pools 8 and
    // 128): MuleType 4 (the battle soldiers', as WW1's) first, then the smallest pool (WW1's battle unit has 8); every
    // candidate is logged with its MuleType and pool, so a live run shows the choice.
    std::string list;for(uint64_t r:resources){Uuid u{};rd(s,r+game::BtUnitResource::Original,u);list+=" "+hex(r)+" UUID "+text(u)+" MuleType "+std::to_string(get<uint8_t>(s,r+MuleTypeOffset,0xff))+" pool "+std::to_string(get<uint32_t>(s,r+game::BtUnitResource::Pool,0));}
    if(resources.size()>1&&*info(kind).body){
#ifndef MUTANT_HUMANLOAD_BODY_CHOICE
        std::vector<uint64_t> four;for(uint64_t r:resources)if(get<uint8_t>(s,r+MuleTypeOffset,0xff)==4)four.push_back(r);
        if(!four.empty())resources=four;
        std::stable_sort(resources.begin(),resources.end(),[&](uint64_t a,uint64_t b){return get<uint32_t>(s,a+game::BtUnitResource::Pool,0)<get<uint32_t>(s,b+game::BtUnitResource::Pool,0);});
        f.chose="chose "+hex(resources[0])+" among"+list;resources.resize(1);
#endif
    }
#ifndef MUTANT_HUMANLOAD_UNIQUE
    if(resources.size()!=1){f.why=std::to_string(resources.size())+" "+name(kind)+" unit resources among the files' "+std::to_string(f.objects.size())+" objects and their references"+(list.empty()?std::string():":"+list);return f;}
#else
    if(resources.empty()){f.why="none";return f;}
#endif
    f.resource=resources[0];
    if(family(kind)==Family::Soldier){f.config=get<uint64_t>(s,f.resource+sp::MuleConfig);if(!f.config||!type(s,f.config))f.why="the soldier resource's config (+0x60) is null or not a reflected object";return f;}
    if(family(kind)>=Family::Gun){
        // A locator of the class from the files for a launcher (its update reads it untested) and an airplane (its entity
        // is the locator's EntityResource +0xb0); a gun gets a locator of its own per actor (ActorApi::gunLocator).
        const uint64_t want=family(kind)==Family::Gun?GunLocatorType:family(kind)==Family::Launcher?LauncherLocatorType:PlaneLocatorType;
        std::vector<uint64_t> locators;
        for(uint64_t o:f.objects)if(type(s,o)==want&&(family(kind)!=Family::Gun||get<uint64_t>(s,o+GunLocatorUnit)==f.resource)&&std::find(locators.begin(),locators.end(),o)==locators.end())locators.push_back(o);
#ifndef MUTANT_HUMANLOAD_ACTOR_LOCATOR
        if(locators.empty()&&family(kind)!=Family::Gun){f.why=std::string("no ")+name(kind)+" locator of its class among the files' objects ("+(family(kind)==Family::Plane?"its entity is the locator's EntityResource":"its update reads it untested")+")";return f;}
#endif
        f.locator=locators.empty()?0:locators[0];f.locators=locators;return f;}
    if(family(kind)==Family::Cliff){
        // His locator: the one DSCliffGameActorLocator of the files whose config (+0xb0) is a DSCliffConfig.
        std::vector<uint64_t> locators;
        for(uint64_t o:f.objects)if(type(s,o)==CliffLocatorType&&type(s,get<uint64_t>(s,o+CliffLocatorConfig))==CliffConfigType&&std::find(locators.begin(),locators.end(),o)==locators.end())locators.push_back(o);
#ifndef MUTANT_HUMANLOAD_CLIFF_LOCATOR
        // Several: the one the live read named (KindInfo::locatorUuid).
        if(locators.size()>1&&std::strlen(info(kind).locatorUuid)==32){const Uuid want=uuidOf(info(kind).locatorUuid);
            std::vector<uint64_t> named;for(uint64_t o:locators)if(get<Uuid>(s,o+8)==want)named.push_back(o);
#ifndef MUTANT_HUMANLOAD_CLIFF_PREFER
            if(named.size()==1)locators=named;
#endif
        }
        if(locators.size()!=1){f.why=std::to_string(locators.size())+" DSCliffGameActorLocator(s) with a DSCliffConfig among the files' objects: none to take";return f;}
#else
        if(locators.empty()){f.why="none";return f;}
#endif
        f.locator=locators[0];f.config=get<uint64_t>(s,f.locator+CliffLocatorConfig);return f;}
    // Higgs's config: the one a locator template of the files names (+0xb0), else the only DSHiggsConfig among them.
    std::vector<uint64_t> configs,named;
    for(uint64_t o:f.objects){
        if(type(s,o)==sp::HiggsConfigType&&std::find(configs.begin(),configs.end(),o)==configs.end())configs.push_back(o);
        if(type(s,o)==HiggsLocatorType){const uint64_t c=get<uint64_t>(s,o+HiggsLocatorConfig);if(c&&type(s,c)==sp::HiggsConfigType&&std::find(named.begin(),named.end(),c)==named.end())named.push_back(c);}}
    const auto& pick=named.size()==1?named:configs;
    if(pick.size()!=1){f.why=std::to_string(configs.size())+" DSHiggsConfig objects and "+std::to_string(named.size())+" named by a locator among the files' objects: none to take";return f;}
    f.config=pick[0];return f;
}
std::string pokeBack(const discovery::Sampler& s,const Api& api,State& state){
    std::string o;
    for(auto it=state.poked.rbegin();it!=state.poked.rend();++it){uint32_t now=0;
        if(!rd(s,it->at,now)||now!=it->written){o+=" "+hex(it->at)+" reads "+std::to_string(now)+", left alone;";continue;}
        api.poke32(it->at,it->before);o+=" "+hex(it->at)+" "+std::to_string(now)+" -> "+std::to_string(get<uint32_t>(s,it->at))+";";}
    state.poked.clear();return o;
}
std::string unregister(const discovery::Sampler& s,const Api& api,State& state){
    if(state.weapons.empty())return {};
    auto t=sp::weaponTables(s,s.base);
    if(!t.read)return "the weapon tables are unreadable ("+t.why+")";
    std::vector<uint64_t> ours;
    if(t.system!=state.weaponSystem){state.weapons.clear();return "the weapon system is another object: nothing unregistered";}
    for(uint64_t w:state.weapons)if(count(t.weapons,w)||count(t.projectiles,w))ours.push_back(w);
    if(!ours.empty()){
        if(!api.units.unregisterWeapons)return "no unregistration adapter";
#ifndef MUTANT_HUMANLOAD_UNREGISTER
        api.units.unregisterWeapons(ours);
#endif
        t=sp::weaponTables(s,s.base);
        for(uint64_t w:ours)if(!t.read||count(t.weapons,w)||count(t.projectiles,w))return "parameter "+hex(w)+" is still in the table after 0x292b820";}
    state.weapons.clear();return {};
}
}
bool world(const discovery::Sampler& s,State& state){
    if(!state.active||!(state.listed||state.resident)||state.stale)return false;
    uint64_t now=0;rd(s,s.base+game::GameActorManager::Slot,now);
#ifndef MUTANT_HUMANLOAD_WORLD
    if(now==state.actors)return false;
#endif
    state.stale=true;state.complete=false;return true;
}
namespace {bool keyOf(const discovery::Sampler&,uint64_t ref,std::string& location,Uuid& uuid);}
namespace {std::unordered_map<uint64_t,std::string> locationsOf(const discovery::Sampler&);}
Progress loaded(const discovery::Sampler& s,const Gate& g,const Api& api,State& state,const Log& log){
    const std::string head=std::string("HUMANLOAD ")+(state.active?name(state.kind):"none")+": ";
    auto refuse=[&](const std::string& why){log(head+"humanloaded refused: "+why+"\n");return Progress::Refused;};
    auto wait=[&](const std::string& why){log(head+"waiting: "+why+"\n");return Progress::Waiting;};
    if(!state.active)return refuse("humanload asked for nothing");
#ifndef MUTANT_HUMANLOAD_GATE
    if(!g.thread)return refuse("not on the game thread");
    if(!g.loaded)return refuse("world unavailable or loading");
#endif
    world(s,state);
    if(state.stale)return refuse("the world changed since the unit was made (another actor manager): humanunload, then humanload again");
    std::string why;const uint64_t M=al::streamingManager(s,why);
    if(!M)return refuse(why);
#ifndef MUTANT_HUMANLOAD_STALE
    if(M!=state.manager)return refuse("the streaming manager changed since humanload: humanunload clears the receipt");
    for(const auto& x:state.slots){const Ref r=reference(s,x.ref);
        if(!r.readable||r.entry!=x.entry||(r.word&0xfffffffffffffull)!=M||!entryNames(s,x.entry,x.file))
            return refuse("the reference of \""+x.file.location+"\" no longer names its entry (a load dropped it?): humanunload clears the receipt");}
#endif
    const Kind kind=state.kind;
    if(state.resident){   // the world's own unit: still there, or refused
        bool there=false;for(const auto& u:sp::readUnits(s,s.base))there=there||u.resource==state.resource;
        if(!there)return refuse("the resident unit is gone from the world (another region?): humanunload clears the receipt");
        return Progress::Complete;}
    if(!state.listed){
        std::string waiting;
        for(const auto& x:state.slots){const Ref r=reference(s,x.ref);if(!loadedRef(r))waiting+=" \""+x.file.location+"\" (flags "+hex(r.flags)+")";}
        if(!waiting.empty())return wait("streaming:"+waiting);
        Found f=search(s,kind,state);
        if(!f.chose.empty())log(head+"several units with the body \""+info(kind).body+"\": "+f.chose+"\n");
        // Launchers and airplanes take their locators from their scenes' objects files (the area file's Scene objects
        // name them at +0x158): listed, so a missing one is named without a replay (live cl2).
        if(family(kind)==Family::Launcher||family(kind)==Family::Plane){size_t n=0;
            for(uint64_t o:f.objects){const uint64_t vt=rva(s,o);if(vt!=al::SceneClass&&vt!=al::SceneResourceClass)continue;
                if(++n>64)break;std::string loc;Uuid u{};const bool linked=keyOf(s,o+al::SceneObjects,loc,u);
                log(head+"scene "+hex(o)+" UUID "+text(get<Uuid>(s,o+8))+" objects file: "+(linked?"\""+loc+"\" "+text(u):std::string("not linked (")+al::referenceText(s,o+al::SceneObjects)+")")+"\n");}
            log(head+std::to_string(n)+" scene(s) among the files' objects\n");}
        // Airplane-class locators: the entity each names (+0xb0 EntityResource) by the loaded file holding it, logged.
        // A scene file with no locator of the class, or a gun kind with no unit (live nk2): each scene file's objects with
        // their classes and the files of what they reference, the read that names what the scene places.
        const bool airplane=f.resource&&family(kind)==Family::Plane&&!f.locators.empty();
        if(airplane||(f.resource&&!f.locator&&family(kind)!=Family::Gun&&family(kind)>=Family::Gun)||(!f.resource&&family(kind)==Family::Gun)){
            const auto held=locationsOf(s);
            auto where=[&](uint64_t o){auto it=held.find(o);return it==held.end()?std::string():it->second;};
            if(airplane)for(size_t i=0;i<f.locators.size()&&i<32;++i){const uint64_t l=f.locators[i],e=get<uint64_t>(s,l+HiggsLocatorConfig);
                log(head+"locator "+hex(l)+" UUID "+text(get<Uuid>(s,l+8))+": entity (+0xb0) "+hex(e)+" held by \""+where(e)+"\"\n");}
            if(!f.locator)for(size_t i=1;i<state.slots.size();++i){const auto objs=contents(s,reference(s,state.slots[i].ref).object);
                log(head+"\""+state.slots[i].file.location+"\": "+std::to_string(objs.size())+" objects\n");
                for(size_t k=0;k<objs.size()&&k<32;++k){std::array<uint64_t,ScanBytes/8> q{};std::vector<std::string> files;
                    if(s.readOnce(objs[k],q.data(),sizeof q))for(uint64_t v:q){const std::string loc=where(v);
                        if(!loc.empty()&&loc!=state.slots[i].file.location&&std::find(files.begin(),files.end(),loc)==files.end()&&files.size()<6)files.push_back(loc);}
                    std::string t;for(const auto& x:files)t+=" \""+x+"\"";
                    log(head+"  object "+std::to_string(k)+" "+hex(objs[k])+" class "+hex(rva(s,objs[k]))+" UUID "+text(get<Uuid>(s,objs[k]+8))+" references objects of"+(t.empty()?std::string(" no other loaded file"):t)+"\n");}}}
        if(!f.resource||!f.why.empty())return refuse("the files are loaded but "+(f.why.empty()?std::string("no unit resource was found"):f.why)+"; humanunload gives them back");
        const uint64_t R=f.resource;
        // One unit per unit resource (0x22facd0 / 0x22fac00 by UUID): refused, unless another load of the mod's listed this
        // very resource: then its unit is shared (no pool written, nothing registered or listed here).
        {Uuid ru{};rd(s,R+game::BtUnitResource::Original,ru);
         for(const auto& u:sp::readUnits(s,s.base)){
            Uuid uu{};const bool same=u.resource==R||(rd(s,u.resource+game::BtUnitResource::Original,uu)&&uu==ru);
#ifdef MUTANT_HUMANLOAD_UNIT
            (void)same;continue;
#endif
            if(!same)continue;
#ifndef MUTANT_HUMANLOAD_SHARE_ANY
            if(u.resource==R&&g.shares&&g.shares(R))
#else
            if(g.shares)
#endif
            {   uint64_t actors=0;rd(s,s.base+game::GameActorManager::Slot,actors);
                state.listed=true;state.shared=true;state.actors=actors;state.resource=R;state.config=f.config;state.locator=f.locator;state.locators=f.locators;
                state.resourceVtable=rva(s,R);state.uuid=ru;
                log(head+"unit "+hex(u.address)+" of resource "+hex(R)+" is another load's of the mod: shared (its pool "+std::to_string(u.pool)+" as that load made it; taken away only by that load)\n");
                break;}
            return refuse("a unit "+hex(u.address)+" of this resource (or of its UUID "+text(ru)+") is loaded already");}}
        if(!state.shared){
        if(!api.units.list||!api.poke32)return refuse("no listing adapter");
        std::ostringstream out;Uuid u{};rd(s,R+game::BtUnitResource::Original,u);
        {std::map<uint64_t,size_t> classes;for(uint64_t o:f.objects)++classes[rva(s,o)];
         std::vector<std::pair<size_t,uint64_t>> top;for(const auto& [c,n]:classes)top.push_back({n,c});std::sort(top.rbegin(),top.rend());
         out<<head<<"the files' objects by class (vtable RVA: count), "<<classes.size()<<" classes:";for(size_t i=0;i<top.size()&&i<16;++i)out<<" "<<hex(top[i].second)<<": "<<top[i].first;out<<"\n";}
        out<<head<<"files loaded: "<<f.objects.size()<<" objects with their references; unit resource "<<hex(R)<<" UUID "<<text(u)<<" class "<<hex(rva(s,R))
           <<", config "<<hex(f.config)<<", body data stream: "<<al::referenceText(s,R+game::BtUnitResource::Body)<<"\n";
        // The weapon parameters the table lacks, from the files: registered with the game's own handler when complete.
        auto ids=weaponIds(s,kind,f.config);auto t=sp::weaponTables(s,s.base);
        // A fixed gun: the FixedGunWeaponId of each fixed gun entity resource among the files' objects (its body file's).
        if(family(kind)==Family::Gun)for(uint64_t o:f.objects)if(type(s,o)==GunEntityResourceType){const uint8_t id=get<uint8_t>(s,o+GunWeaponId);
            if(std::find(ids.begin(),ids.end(),id)==ids.end())ids.push_back(id);}
        std::vector<uint64_t> add;
        if(!t.read)out<<head<<"weapon tables unreadable ("<<t.why<<"): nothing registered\n";
        else{
            auto after=t;
            auto have=[&](uint64_t o){return std::find(add.begin(),add.end(),o)!=add.end();};
            for(uint8_t id:ids){
                if(sp::weaponIncomplete(s,t,id).empty())continue;
                if(find(t.weapons,id)){out<<head<<"weapon id "<<hex(id)<<" ("<<sp::weaponName(id)<<"): the table's parameter is incomplete and another is not registered beside it\n";continue;}
                uint64_t w=0;for(uint64_t o:f.objects)if(type(s,o)==sp::WeaponParameterType&&get<uint8_t>(s,o+sp::WeaponParameterId)==id){w=o;break;}
                if(!w){out<<head<<"weapon id "<<hex(id)<<" ("<<sp::weaponName(id)<<"): no parameter in the table nor in the files\n";continue;}
                if(!have(w)){add.push_back(w);after.weapons.push_back({id,w});}
                // Its magazines' projectiles: the table's, or the files'.
                for(uint64_t list:{w+sp::ParameterMagazines,w+sp::ParameterSubMagazines})for(uint8_t m:bytes(s,list).value_or(std::vector<uint8_t>{})){
                    const uint64_t magazine=find(t.magazines,m);uint8_t pid=0;
                    if(!magazine||!rd(s,magazine+sp::MagazineProjectile,pid)||find(after.projectiles,pid))continue;
                    for(uint64_t o:f.objects)if(type(s,o)==sp::ProjectileParameterType&&get<uint8_t>(s,o+sp::WeaponParameterId)==pid){
                        if(!have(o)){add.push_back(o);after.projectiles.push_back({pid,o});}break;}}}
            // Only a weapon parameter that will be complete is registered.
            for(auto it=add.begin();it!=add.end();){
                if(type(s,*it)!=sp::WeaponParameterType){++it;continue;}
                const uint8_t id=get<uint8_t>(s,*it+sp::WeaponParameterId);const auto bad=sp::weaponIncomplete(s,after,id);
#ifndef MUTANT_HUMANLOAD_COMPLETE
                if(!bad.empty()){out<<head<<"weapon parameter "<<hex(*it)<<" (id "<<hex(id)<<") is NOT registered: it would be incomplete: "<<bad<<"\n";it=add.erase(it);continue;}
#endif
                ++it;}
            // Higgs's and Cliff's ids that neither the table nor the files have: a stand-in copied from a complete world weapon.
            if(family(kind)==Family::Higgs||family(kind)==Family::Cliff||family(kind)==Family::Gun)for(uint8_t id:ids){
                if(!id||sp::weaponIncomplete(s,after,id).empty()||find(after.weapons,id))continue;
                uint64_t tpl=0;uint8_t from=0;
                for(uint8_t c:TemplateWeapons)if(!tpl&&sp::weaponIncomplete(s,t,c).empty()){tpl=find(t.weapons,c);from=c;}
#ifndef MUTANT_HUMANLOAD_STANDIN_TEMPLATE
                if(!tpl||type(s,tpl)!=sp::WeaponParameterType){out<<head<<"weapon id "<<hex(id)<<": no complete world weapon ("<<hex(TemplateWeapons[0])<<", "<<hex(TemplateWeapons[1])<<", "<<hex(TemplateWeapons[2])<<") to copy a stand-in from\n";continue;}
#else
                if(!tpl)tpl=find(t.weapons,0);
#endif
                if(!api.allocate||!api.write){out<<head<<"weapon id "<<hex(id)<<": no memory adapter for a stand-in\n";continue;}
                std::array<uint8_t,WeaponParameterSize> b{};
                if(!s.read(tpl,b.data(),b.size())){out<<head<<"the template "<<hex(tpl)<<" is unreadable\n";continue;}
                const uint32_t count=StandInReferences;std::memcpy(b.data()+sp::RefCount,&count,4);
                b[sp::WeaponParameterId]=id;b[8+15]^=uint8_t(0x5a^id);
#ifndef MUTANT_HUMANLOAD_STANDIN_ENTITY
                std::memset(b.data()+sp::ParameterEntity,0,8);std::memset(b.data()+sp::ParameterInCase,0,8);
#endif
                const uint64_t copy=api.allocate(b.size());
                if(!copy){out<<head<<"weapon id "<<hex(id)<<": the stand-in's memory was not given\n";continue;}
                api.write(copy,b.data(),b.size());
                std::array<uint8_t,WeaponParameterSize> back{};
                if(!s.read(copy,back.data(),back.size())||back!=b){out<<head<<"weapon id "<<hex(id)<<": the stand-in did not read back\n";continue;}
                add.push_back(copy);after.weapons.push_back({id,copy});state.standIns.push_back(copy);
                out<<head<<"weapon id "<<hex(id)<<" ("<<sp::weaponName(id)<<"): a stand-in "<<hex(copy)<<" copied from "<<hex(from)<<" ("<<sp::weaponName(from)<<") "<<hex(tpl)
                   <<", no weapon entity (+0x80, +0xf0 null)\n";}
            if(std::none_of(add.begin(),add.end(),[&](uint64_t o){return type(s,o)==sp::WeaponParameterType;}))add.clear();}
        // The class's id range (0x22facd0 skips a resource whose ids would pass 0x2000 and makes nothing): the open world's
        // units of the class (every MULE-class unit shares the soldiers' range) leave room for so many ids.
        {const uint64_t cls=family(kind)==Family::Higgs?sp::HiggsUnitVtable:family(kind)==Family::Cliff?sp::CliffUnitVtable:family(kind)==Family::Soldier?game::DSMuleGameActorUnit::Vtable
            :family(kind)==Family::Gun?GunUnitVtable:family(kind)==Family::Launcher?LauncherUnitVtable:PlaneUnitVtable;
         uint32_t end=0;for(const auto& u:sp::readUnits(s,s.base))if(u.vtable==cls)end=std::max(end,u.first+u.pool);
         const uint32_t want=(family(kind)==Family::Higgs&&state.pool>1)?(get<uint32_t>(s,R+game::BtUnitResource::Pool,1)+state.pool):std::max(get<uint32_t>(s,R+game::BtUnitResource::Pool,0),state.pool);
#ifndef MUTANT_HUMANLOAD_ID_RANGE
         if(end+uint64_t(want)>0x2000)return refuse("pool "+std::to_string(want)+" does not fit the class's ids: its units end at "+std::to_string(end)+", so at most "
             +std::to_string(end>=0x2000?0:0x2000-end)+" more (the listing would pass 0x2000 and make nothing); nothing written");
#endif
        }
        // pool N before the unit is made (its init reads R+0x20 and R+0x24 once); a soldier's reinforcement limit too.
        // Higgs: one unit of pool > 1 is unsafe (0x2ff01a0 makes fresh bodies only for actors[0]), so the template stays
        // at pool 1 (holding his body data loaded) while higgsat clones one private 1-actor unit per Higgs.
#ifndef MUTANT_HUMANLOAD_HIGGS_POOL
        if(state.pool&&family(kind)==Family::Higgs){
            out<<head<<"Higgs template unit kept at pool "<<get<uint32_t>(s,R+game::BtUnitResource::Pool,0)<<" (each Higgs clones a private 1-actor unit; asked "<<state.pool<<")\n";
        }else
#endif
        if(state.pool){
            uint32_t before=0;
            // A pool the file already has at N or more is kept (WW2 and Vietnam units read 128, live nk1): raised only when smaller.
            if(!rd(s,R+game::BtUnitResource::Pool,before)||before<1||before>PoolCeiling)return refuse("the unit resource's pool (R+0x20) reads "+std::to_string(before)+"; nothing written");
            auto raise=[&](uint64_t at,const char* what,bool always)->bool{
                int32_t now=0;if(!rd(s,at,now))return false;
                if(!always&&(now<0||uint32_t(now)>=state.pool)){out<<head<<what<<" "<<now<<" (enough"<<(now<0?": no limit":"")<<")\n";return true;}
                api.poke32(at,state.pool);const uint32_t back=get<uint32_t>(s,at);
#ifndef MUTANT_HUMANLOAD_POOL_VERIFY
                if(back!=state.pool){api.poke32(at,uint32_t(now));return false;}
#endif
                state.poked.push_back({at,uint32_t(now),state.pool});out<<head<<what<<" "<<now<<" -> "<<back<<" (read back)\n";return true;};
#ifndef MUTANT_HUMANLOAD_POOL_KEEP
            if(!raise(R+game::BtUnitResource::Pool,"pool (R+0x20 MaxInstanceCount)",false)
#else
            if(!raise(R+game::BtUnitResource::Pool,"pool (R+0x20 MaxInstanceCount)",true)   // the mutant: written even over a larger pool
#endif
               ||!raise(R+game::BtUnitResource::Entities,"entity count (R+0x24 MaxEntityCount)",false)
               ||(family(kind)==Family::Soldier&&!raise(R+sp::ResourceReinforceMax,"reinforcement limit (R+0x78 ReinforceMaxCount)",false))){
                const auto back=pokeBack(s,api,state);return refuse("a pool value did not read back as written: written back:"+back+" not listed");}}
        if(!add.empty()){
            if(!api.units.registerWeapons){pokeBack(s,api,state);return refuse("no weapon registration adapter; pool written back");}
            state.weaponSystem=t.system;state.weapons=add;   // ownership before the native runs
            api.units.registerWeapons(add);
            const auto now=sp::weaponTables(s,s.base);
            for(uint64_t o:add){const bool weapon=type(s,o)==sp::WeaponParameterType;const uint32_t n=now.read?count(weapon?now.weapons:now.projectiles,o):0;
                out<<head<<(weapon?"weapon parameter ":"projectile parameter ")<<hex(o)<<" id "<<hex(get<uint8_t>(s,o+sp::WeaponParameterId))
                   <<(weapon?std::string(" (")+sp::weaponName(get<uint8_t>(s,o+sp::WeaponParameterId))+")":std::string())<<" registered (0x29281f0): in the table "<<n<<" time(s)\n";}
            out<<head<<"weapon parameters "<<t.weapons.size()<<" -> "<<(now.read?std::to_string(now.weapons.size()):std::string("unreadable"))<<"\n";}
        api.units.list(R);
        uint64_t actors=0;rd(s,s.base+game::GameActorManager::Slot,actors);const sp::Unit* made=nullptr;const auto units=sp::readUnits(s,s.base);
        for(const auto& x:units)if(x.resource==R)made=&x;
#ifndef MUTANT_HUMANLOAD_LISTED
        if(!made){const auto w=unregister(s,api,state);const auto p=pokeBack(s,api,state);
            log(out.str());return refuse("no unit names the resource after 0x22facd0: weapons "+(w.empty()?std::string("unregistered"):w)+", pool written back:"+p);}
#endif
        state.listed=true;state.actors=actors;state.resource=R;state.config=f.config;state.locator=f.locator;state.locators=f.locators;state.resourceVtable=rva(s,R);rd(s,R+game::BtUnitResource::Original,state.uuid);
        out<<head<<"unit "<<hex(made?made->address:0)<<" made (0x22facd0): pool "<<(made?made->pool:0)<<", first id "<<(made?made->first:0)<<"\n";
        log(out.str());}}
    const int body=sp::bodyStream(s,state.resource);
    // A shell launcher's and an airplane's unit resource has no body data of its own (live sk2: R+0x38 names the
    // shared empty entry, Location "", UUID 0): the airplane's entity is its locator's EntityResource (+0xb0).
    const bool bodiless=family(kind)==Family::Launcher||family(kind)==Family::Plane;
#ifndef MUTANT_HUMANLOAD_BODILESS
    if(bodiless&&body!=2&&al::cString(s,get<uint64_t>(s,get<uint64_t>(s,get<uint64_t>(s,state.resource+game::BtUnitResource::Body))))!="")
        return wait("the unit's body data names a Location: "+al::referenceText(s,state.resource+game::BtUnitResource::Body));
#endif
    if(!bodiless&&body!=2)return wait(std::string("the unit's body data is ")+(body?"linked, not loaded":"not linked")+": "+al::referenceText(s,state.resource+game::BtUnitResource::Body));
    state.complete=true;
    if(family(kind)==Family::Soldier)log(head+"unit resource "+hex(state.resource)+": MuleType "+std::to_string(get<uint8_t>(s,state.resource+MuleTypeOffset,0xff))
        +", body \""+bodyLocation(s,state.resource)+"\"\n");
    log(head+"loaded: unit resource "+hex(state.resource)+", config "+hex(state.config)+", body data "+hex(sp::bodyData(s,state.resource))+", "+std::to_string(state.weapons.size())
        +" parameter(s) registered here; "+(family(state.kind)==Family::Higgs?std::string("higgsat X Y Z [phase] makes one Higgs per free actor"):family(state.kind)==Family::Cliff?std::string("cliffat X Y Z makes one Cliff per free actor")
            :family(state.kind)==Family::Soldier?std::string("warriorat N X Y Z makes soldiers"):std::string("humanat ")+name(state.kind)+" N X Y Z [yaw] makes them")+"\n");
    return Progress::Complete;
}
bool sharable(const std::array<State,Kinds>& loads,Kind asking,uint64_t resource){
    if(!resource)return false;
    for(const auto& l:loads)if(l.active&&l.kind!=asking&&l.listed&&!l.stale&&!l.shared&&!l.resident&&l.resource==resource)return true;
    return false;
}
std::vector<Kind> sharersOf(const std::array<State,Kinds>& loads,Kind owner){
    std::vector<Kind> v;const auto& o=loads[size_t(owner)];
    if(!o.active||!o.resource||o.shared)return v;
    for(const auto& l:loads)if(l.active&&l.kind!=owner&&l.shared&&l.resource==o.resource)v.push_back(l.kind);
#ifdef MUTANT_HUMANLOAD_SHARERS_NONE
    v.clear();
#endif
    return v;
}
std::string sharedBy(const std::array<State,Kinds>& loads,Kind owner){
    const auto& o=loads[size_t(owner)];
    if(!o.active||!o.resource||o.shared)return {};
#ifndef MUTANT_HUMANLOAD_SHARED_GONE
    for(const auto& l:loads)if(l.active&&l.kind!=owner&&l.shared&&l.resource==o.resource)return std::string(name(l.kind))+"'s load shares its unit: humanunload "+name(l.kind)+" first";
#endif
    return {};
}
bool unload(const discovery::Sampler& s,const Gate& g,const Api& api,State& state,const Log& log){
    const std::string head=std::string("HUMANLOAD ")+(state.active?name(state.kind):"none")+": ";
    auto refuse=[&](const std::string& why){log(head+"humanunload refused: "+why+"; nothing written\n");return false;};
    if(!state.active)return refuse("humanload asked for nothing");
#ifndef MUTANT_HUMANLOAD_GATE
    if(!g.thread)return refuse("not on the game thread");
    if(!g.loaded)return refuse("world unavailable or loading");
#endif
#ifndef MUTANT_HUMANLOAD_BUSY
    if(g.busy)if(auto why=g.busy(state.kind);!why.empty())return refuse(why);
#endif
    world(s,state);
    std::ostringstream out;
    // The unit: only this world's, only when no actor of it lives (an actor without its unit would read freed data).
    if(state.shared)out<<head<<"the unit was shared with another load: left to it\n";
    else if(state.listed&&!state.stale){
        const sp::Unit* unit=nullptr;const auto units=sp::readUnits(s,s.base);for(const auto& u:units)if(u.resource==state.resource)unit=&u;
#ifndef MUTANT_HUMANLOAD_LIVE
        if(unit&&unit->live)return refuse(std::to_string(unit->live)+" live actor(s) of the unit: release them first (higgsrelease / warriorrelease)");
#endif
        if(unit){
            if(!api.units.unlist)return refuse("no unlisting adapter");
            api.units.unlist(state.resource);
            bool gone=true;for(const auto& u:sp::readUnits(s,s.base))if(u.resource==state.resource)gone=false;
            if(!gone)return refuse("the unit still names the resource after 0x22fb000");
            out<<head<<"unit "<<hex(unit->address)<<" taken away (0x22fb000)\n";}
        else out<<head<<"no unit names the resource now: nothing to take away\n";}
    else if(state.listed)out<<head<<"the unit was the old world's: not touched\n";
    std::string why;const uint64_t M=al::streamingManager(s,why);
    bool fresh=M&&M==state.manager;
    for(const auto& x:state.slots){const Ref r=reference(s,x.ref);if(!r.readable||r.entry!=x.entry||!entryNames(s,x.entry,x.file))fresh=false;}
    // The files are still the mod's: the objects named here are those humanloaded found.
    if(fresh){
        if(const auto w=unregister(s,api,state);!w.empty())out<<head<<"weapons: "<<w<<"\n";else if(state.listed)out<<head<<"weapon parameters registered here: unregistered (0x292b820)\n";
        if(!state.poked.empty())out<<head<<"pool values written back:"<<pokeBack(s,api,state)<<"\n";
        if(api.request&&api.unlink)for(const auto& x:state.slots){api.request(x.ref,0);api.unlink(x.ref);
            out<<head<<"\""<<x.file.location<<"\" released (level 0) and unlinked: "<<al::referenceText(s,x.ref)<<"\n";}}
    else out<<head<<"the streaming manager or an entry changed (a load dropped it?): nothing written; receipt cleared\n";
    state=State{};log(out.str()+head+"given back\n");return true;
}
std::optional<sp::KeptHiggs> adoptHiggs(const discovery::Sampler& s,const State& state,std::string& why){
    if(!state.active||family(state.kind)!=Family::Higgs||!state.complete||state.stale){why="no complete humanload higgs";return std::nullopt;}
    sp::KeptHiggs h;auto& k=h.refs;k.resource=state.resource;k.resourceVtable=state.resourceVtable;k.uuid=state.uuid;k.listed=true;k.manager=state.actors;k.streamed=true;
    h.config=state.config;
    if(type(s,h.config)!=sp::HiggsConfigType||!s.read(h.config+0x40,h.lives.data(),12)){why="the config is not a readable DSHiggsConfig";return std::nullopt;}
    for(float life:h.lives)if(!std::isfinite(life)||life<=0||life>=1e8f){why="a phase life of the config reads "+std::to_string(life);return std::nullopt;}
    const auto stamina=higgsStamina(s,why);if(!stamina)return std::nullopt;
    h.stamina=*stamina;return h;
}
std::optional<sp::KeptWarrior> adoptWarrior(const discovery::Sampler& s,const State& state,std::string& why){
    if(!state.active||family(state.kind)!=Family::Soldier||!state.complete||state.stale){why="no complete humanload soldier";return std::nullopt;}
    sp::KeptWarrior k;k.resource=state.resource;k.resourceVtable=state.resourceVtable;k.uuid=state.uuid;k.listed=true;k.manager=state.actors;k.streamed=true;
    k.config=state.config;const auto ids=bytes(s,k.config+sp::ConfigWeaponIds);
    if(!ids){why="the config's weapon ids are unreadable";return std::nullopt;}
    k.weaponIds=*ids;k.weaponIdsRead=true;
    const auto t=sp::weaponTables(s,s.base);k.zeroAtKeep=t.read&&find(t.weapons,0)!=0;
    return k;
}

void spawnHiggs(const discovery::Sampler& s,const sp::Vec3& at,uint32_t phase,sp::HiggsContext context,sp::HiggsState& state,const sp::HiggsApi& api,const Log& log){
    sp::Command c;c.verb=sp::Verb::HiggsAt;c.hasAt=true;c.at=at;c.mode=phase;context.gate.puppetProbe=true;
    sp::higgsRun(s,s.base,c,context,state,api,log);
}
void releaseHiggs(const discovery::Sampler& s,sp::HiggsContext context,sp::HiggsState& state,const sp::HiggsApi& api,const Log& log){
    sp::Command c;c.verb=sp::Verb::HiggsRelease;context.gate.puppetProbe=true;sp::higgsRun(s,s.base,c,context,state,api,log);
}
void spawnSoldiers(const discovery::Sampler& s,uint32_t count,const sp::Vec3& at,int weapon,const sp::MuleApi& api,sp::WarriorState& state,const Log& log){
    sp::Command c;c.verb=sp::Verb::WarriorAt;c.count=count;c.hasAt=true;c.at=at;c.weapon=weapon;sp::warriorAt(s,s.base,c,api,state,log);
}
void releaseSoldiers(const discovery::Sampler& s,const sp::MuleApi& api,sp::WarriorState& state,const Log& log){sp::warriorRelease(s,s.base,api,state,log);}

std::optional<uint8_t> gunWeapon(const discovery::Sampler& s,uint64_t resource){
    const uint64_t body=sp::bodyData(s,resource);if(!body)return std::nullopt;
    const uint64_t entity=get<uint64_t>(s,body+game::BtUnitResource::Body);
    if(!entity||type(s,entity)!=GunEntityResourceType)return std::nullopt;
    return get<uint8_t>(s,entity+GunWeaponId);
}
// ---- Cliff ----
bool CliffState::world(uint64_t p,uint64_t m,bool loaded){
    bool changed=false;
#ifndef MUTANT_HUMANLOAD_CLIFF_WORLD
    if(!loaded||!p||!m||p!=porter||m!=manager){changed=!owned.empty();owned.clear();}
#endif
    porter=loaded?p:0;manager=loaded?m:0;return changed;
}
namespace {
// Cliff's unit and its pool, each actor checked: class, id (kind 23, first + slot), live byte, unit.
struct CliffPool {uint64_t unit=0;uint32_t first=0,pool=0;std::vector<CliffOwned> slots;std::vector<uint8_t> live;std::string why;};
CliffPool cliffPool(const discovery::Sampler& s,uint64_t resource){
    CliffPool p;size_t n=0;
    for(const auto& u:sp::readUnits(s,s.base))if(u.resource==resource){++n;p.unit=u.address;p.first=u.first;p.pool=u.pool;}
    if(n!=1||rva(s,p.unit)!=sp::CliffUnitVtable){p.why=std::to_string(n)+" unit(s) name the Cliff resource, or not of Cliff's unit class";p.unit=0;return p;}
    if(!p.pool||p.pool>PoolCeiling||p.first+p.pool>0x2000){p.why="Cliff's pool reads "+std::to_string(p.pool);p.unit=0;return p;}
    uint64_t actors=0;rd(s,p.unit+game::GameActorUnit::Actors,actors);
    for(uint32_t i=0;i<p.pool;++i){CliffOwned x;x.unit=p.unit;uint8_t live=2;
        if(!rd(s,actors+8*uint64_t(i),x.actor)||rva(s,x.actor)!=CliffActorVtable||!rd(s,x.actor+8,x.id)||(x.id&game::GameActor::NoActor)!=((23u<<13)|(p.first+i))
           ||!rd(s,x.actor+game::GameActor::Live,live)||live>1||get<uint64_t>(s,x.actor+game::GameActor::Unit)!=p.unit){p.why="Cliff pool actor "+std::to_string(i)+" class/id/live/unit contract differs";p.unit=0;return p;}
        x.id&=game::GameActor::NoActor;p.slots.push_back(x);p.live.push_back(live);}
    return p;
}
}
bool cliffAt(const discovery::Sampler& s,const State& state,const sp::Vec3& at,CliffState& cs,const CliffApi& api,const Log& log){
    auto refuse=[&](const std::string& why){log("HUMANLOAD cliffat refused: "+why+"\n");return false;};
    if(!state.active||family(state.kind)!=Family::Cliff||!state.complete||state.stale)return refuse("no complete humanload cliff (humanload cliff, then humanloaded until loaded)");
    if(!std::all_of(at.begin(),at.end(),[](double v){return std::isfinite(v)&&std::fabs(v)<100000;}))return refuse("X Y Z must be finite");
    if(!api.find||!api.release||!api.insert)return refuse("no native adapter");
#ifndef MUTANT_HUMANLOAD_CLIFF_WEAPONS
    // His weapon component asks for 0x4c and 0x5b and reads the answer untested (as Higgs's does: 0x293a5c1).
    if(const auto missing=sp::weaponsMissing(s,s.base,{CliffRifle,CliffHandGun,0});!missing.empty())return refuse("his weapon component would fault (0x293a5c1): "+missing);
#endif
    // The locator and its config the initializer reads untested: still the file's objects of their classes.
#ifndef MUTANT_HUMANLOAD_CLIFF_CHECK
    if(type(s,state.locator)!=CliffLocatorType||get<uint64_t>(s,state.locator+CliffLocatorConfig)!=state.config||type(s,state.config)!=CliffConfigType)
        return refuse("the file's Cliff locator "+hex(state.locator)+" or its config "+hex(state.config)+" changed");
    if(sp::bodyStream(s,state.resource)!=2)return refuse("Cliff's body data is not loaded");
#endif
    const auto p=cliffPool(s,state.resource);
    if(!p.unit)return refuse(p.why);
#ifndef MUTANT_HUMANLOAD_CLIFF_BODIES
    // No body another Cliff of the unit had (bodypool.h; live mx2 faulted 700 ms after a release in the same unit).
    {const auto c=bodypool::clear(s,p.unit,api.find,api.destroyBody,[&](const std::string& row){log("HUMANLOAD "+row);},"cliffat");
     if(c.room!=bodypool::Room::Ready)return refuse(c.why);}
#endif
    size_t slot=p.slots.size();for(size_t i=0;i<p.slots.size();++i)if(!p.live[i]){slot=i;break;}
#ifndef MUTANT_HUMANLOAD_CLIFF_ROOM
    if(slot==p.slots.size())return refuse("Cliff's pool of "+std::to_string(p.pool)+" is fully occupied (humanload cliff pool N makes a larger one)");
    if(api.find(p.slots[slot].id))return refuse("the free actor's id still resolves");
#else
    if(slot==p.slots.size())slot=0;
#endif
    CliffOwned o=p.slots[slot];uint64_t locator=state.locator;
    // Unique setup+0 (actor+0xc) verified absent from S+0x38 and S+0x68 (research/multi-higgs.md: Cliff registers with
    // kind 6 at 0x2fc1132 -> 0x2b914b0, same duplicate-serial short-circuit and S+0x68 aliasing as Higgs).
    uint32_t serial=0;
#ifdef MUTANT_HUMANLOAD_CLIFF_SERIAL
    serial=0x636c6966u;
#else
    const auto alloc=bodypool::allocateSerial(s,o.id,0x636c6966u,cs.serialCounter);
    if(!alloc.value)return refuse(alloc.why);
    serial=alloc.value;
#endif
    o.serial=serial;
#ifndef MUTANT_HUMANLOAD_CLIFF_OWN_LOCATOR
    // His own locator with a battle point at his place: the file's would teleport him to the WW1 map's (live mx2).
    if(api.locator){
        const uint64_t mine=api.locator(at,state.locator);
        const uint64_t point0=get<uint64_t>(s,state.locator+CliffLocatorBattlePoint),point=mine?get<uint64_t>(s,mine+CliffLocatorBattlePoint):0;
        sp::Vec3 place{};const bool placed=point&&s.read(point+BattlePointPlace,place.data(),24)&&place==at;
        if(!mine||type(s,mine)!=CliffLocatorType||get<uint64_t>(s,mine+CliffLocatorConfig)!=state.config||zero(get<Uuid>(s,mine+8))
           ||get<Uuid>(s,mine+8)!=get<Uuid>(s,mine+sp::LocatorOriginal)||(point0?!(placed&&point!=point0&&type(s,point)==type(s,point0)):point!=0)){
            if(mine&&api.destroyLocator)api.destroyLocator(mine);
            return refuse("his own locator was not made as asked (class, config, OriginalUUID = ObjectUUID, the battle point at his place): given back, no Cliff");}
        locator=mine;o.locator=mine;o.locatorKey=get<Uuid>(s,mine+8);}
#endif
    cs.owned.push_back(o);   // ownership before the native call: a failure releases this slot only
    auto forget=[&]{cs.owned.erase(std::remove_if(cs.owned.begin(),cs.owned.end(),[&](const CliffOwned& x){return x.actor==o.actor;}),cs.owned.end());
        if(o.locator&&api.destroyLocator)api.destroyLocator(o.locator);};
    uint32_t id=game::GameActor::NoActor;bool inserted=false;
    try{inserted=api.insert(o.unit,at,locator,o.serial,id);}catch(const std::exception& e){log(std::string("HUMANLOAD cliffat: the insertion threw: ")+e.what()+"\n");}
    const bool live=get<uint8_t>(s,o.actor+game::GameActor::Live)==1;
#ifndef MUTANT_HUMANLOAD_CLIFF_VERIFY
    if(!inserted||(id&game::GameActor::NoActor)!=o.id||api.find(o.id)!=o.actor||!live||get<uint64_t>(s,o.actor+game::GameActor::Locator)!=locator||get<uint32_t>(s,o.actor+bodypool::ActorSerial)!=o.serial){
        if(live&&api.release(o.id)&&!api.find(o.id)){forget();return refuse("the insertion did not give the expected actor: released at once");}
        if(!live){forget();return refuse("the insertion made no actor");}
        return refuse("the insertion did not give the expected actor and its release was not verified: it stays owned for cliffrelease");}
#endif
    if(o.locator&&api.poke){const uint32_t id32=o.id;const uint8_t one=1;api.poke(o.locator+sp::LocatorActorId,&id32,4);api.poke(o.locator+sp::LocatorLive,&one,1);}
    log("HUMANLOAD cliffat: id "+hex(o.id)+" actor "+hex(o.actor)+" at "+std::to_string(at[0])+" "+std::to_string(at[1])+" "+std::to_string(at[2])
        +(o.locator?" with his own locator "+hex(o.locator)+" (battle point "+hex(get<uint64_t>(s,o.locator+CliffLocatorBattlePoint))+" at his place)":" with the file's locator "+hex(state.locator))
        +"; owned "+std::to_string(cs.owned.size())+" of pool "+std::to_string(p.pool)+"; AI unverified\n");
    return true;
}
bool cliffRelease(const discovery::Sampler& s,CliffState& cs,const CliffApi& api,const Log& log){
    if(cs.owned.empty()){log("HUMANLOAD cliffrelease: no owned Cliff\n");return true;}
    if(!api.find||!api.release){log("HUMANLOAD cliffrelease refused: no native adapter\n");return false;}
    bool all=true;
    for(size_t i=cs.owned.size();i-->0;){const auto o=cs.owned[i];
#ifndef MUTANT_HUMANLOAD_CLIFF_OWNED
        // The same id in a reused slot with another locator is another Cliff now (live mx4 with Higgs): never released here.
        if(api.find(o.id)!=o.actor||rva(s,o.actor)!=CliffActorVtable||get<uint64_t>(s,o.actor+game::GameActor::Unit)!=o.unit
           ||(o.locator&&get<uint64_t>(s,o.actor+game::GameActor::Locator)!=o.locator)){
            if(o.locator&&get<uint64_t>(s,o.actor+game::GameActor::Locator)!=o.locator&&type(s,o.locator)==CliffLocatorType&&get<Uuid>(s,o.locator+8)==o.locatorKey&&api.destroyLocator)api.destroyLocator(o.locator);
            log("HUMANLOAD cliffrelease: id "+hex(o.id)+" no longer names the actor made here: nothing released, forgotten\n");cs.owned.erase(cs.owned.begin()+std::ptrdiff_t(i));continue;}
#endif
#ifndef MUTANT_HUMANLOAD_CLIFF_SET
        // His release erases his rows of the game's locator set unchecked (bodypool.h, live mx4): all must be there.
        if(const auto why=bodypool::releasable(s,o.actor);!why.empty()){all=false;log("HUMANLOAD cliffrelease: id "+hex(o.id)+" NOT released: "+why+"; still owned\n");continue;}
#endif
        const bool ok=api.release(o.id)&&!api.find(o.id)&&get<uint8_t>(s,o.actor+game::GameActor::Live,1)==0;
        // His own locator: its actor bookkeeping cleared and given back, only while it is still the one made for him.
        if(ok&&o.locator&&type(s,o.locator)==CliffLocatorType&&get<Uuid>(s,o.locator+8)==o.locatorKey){
            const uint32_t none=game::GameActor::NoActor;const uint8_t zero8=0;if(api.poke){api.poke(o.locator+sp::LocatorActorId,&none,4);api.poke(o.locator+sp::LocatorLive,&zero8,1);}
            if(api.destroyLocator)api.destroyLocator(o.locator);}
        if(ok){cs.owned.erase(cs.owned.begin()+std::ptrdiff_t(i));log("HUMANLOAD cliffrelease: id "+hex(o.id)+" released (lookup gone, live 0)\n");}
        else{all=false;log("HUMANLOAD cliffrelease: id "+hex(o.id)+" release NOT verified: still owned\n");}}
    return all;
}

// ---- WW1 fixed guns, shell launchers, airplanes ----
bool ActorState::world(uint64_t p,uint64_t m,bool loaded){
    bool changed=false;
#ifndef MUTANT_HUMANLOAD_ACTOR_WORLD
    if(!loaded||!p||!m||p!=porter||m!=manager){changed=!owned.empty();owned.clear();}
#endif
    porter=loaded?p:0;manager=loaded?m:0;return changed;
}
namespace {
uint64_t actorVtable(Family f){return f==Family::Gun?GunActorVtable:f==Family::Launcher?LauncherActorVtable:PlaneActorVtable;}
uint64_t unitVtable(Family f){return f==Family::Gun?GunUnitVtable:f==Family::Launcher?LauncherUnitVtable:PlaneUnitVtable;}
// The kind's unit and its pool actors (class, live byte, unit, id as the actor holds it).
struct Pool {uint64_t unit=0;std::vector<Owned> slots;std::vector<uint8_t> live;std::string why;};
Pool poolOf(const discovery::Sampler& s,Kind kind,uint64_t resource){
    Pool p;size_t n=0;uint32_t pool=0;
    for(const auto& u:sp::readUnits(s,s.base))if(u.resource==resource){++n;p.unit=u.address;pool=u.pool;}
    const Family f=family(kind);
    if(n!=1||rva(s,p.unit)!=unitVtable(f)){p.why=std::to_string(n)+" unit(s) name the resource, or not of the "+name(kind)+" unit class";p.unit=0;return p;}
    if(!pool||pool>4096){p.why="the pool reads "+std::to_string(pool);p.unit=0;return p;}
    uint64_t actors=0;rd(s,p.unit+game::GameActorUnit::Actors,actors);
    for(uint32_t i=0;i<pool;++i){Owned x;x.kind=kind;x.unit=p.unit;uint8_t live=2;
        if(!rd(s,actors+8*uint64_t(i),x.actor)||rva(s,x.actor)!=actorVtable(f)||!rd(s,x.actor+8,x.id)||!rd(s,x.actor+game::GameActor::Live,live)||live>1
           ||get<uint64_t>(s,x.actor+game::GameActor::Unit)!=p.unit){p.why="pool actor "+std::to_string(i)+" class/live/unit contract differs";p.unit=0;return p;}
        x.id&=game::GameActor::NoActor;p.slots.push_back(x);p.live.push_back(live);}
    return p;
}
}
Uuid shellUuid(Shell k){return k==Shell::Mortar?uuidOf("220e15ffe1604211a566fd78f6fd5249"):k==Shell::Gas?uuidOf("bf36b861dcfd4765b4473aed00e70592"):Uuid{};}
uint32_t actorsAt(const discovery::Sampler& s,const State& state,uint32_t count,const sp::Vec3& at,float yaw,ActorState& as,const ActorApi& api,const Log& log,Shell shell,const std::vector<spawners::Vec3>& spots){
    const std::string head=std::string("HUMANLOAD humanat ")+name(state.kind)+": ";
    auto refuse=[&](const std::string& why){log(head+"refused: "+why+"\n");return 0u;};
    if(!state.active||family(state.kind)<Family::Gun||!state.complete||state.stale)return refuse("no complete humanload of a gun, launcher or plane kind");
    if(!count||count>MaxAt)return refuse("count 1.."+std::to_string(MaxAt));
    if(!std::all_of(at.begin(),at.end(),[](double v){return std::isfinite(v)&&std::fabs(v)<100000;})||!std::isfinite(yaw))return refuse("X Y Z and yaw must be finite");
    if(!api.find||!api.release||!api.insert||!api.poke)return refuse("no native adapter");
    const Family f=family(state.kind);
    // A launcher's locator by its shell (the ShellResource it names at +0xb0): the first of the files' that does.
    uint64_t chosen=state.locator;
    if(f==Family::Launcher&&shell!=Shell::Any){chosen=0;const Uuid want=shellUuid(shell);
        for(uint64_t l:state.locators)if(!chosen&&get<Uuid>(s,get<uint64_t>(s,l+HiggsLocatorConfig)+8)==want)chosen=l;
#ifndef MUTANT_HUMANLOAD_SHELL
        if(!chosen)return refuse(std::string("no launcher locator of the files names the ")+(shell==Shell::Mortar?"mortar":"poison gas")+" shell");
#else
        if(!chosen)chosen=state.locator;
#endif
    }
#ifndef MUTANT_HUMANLOAD_ACTOR_CHECK
    // The locator the initializer or the update reads untested: still the file's object of its class.
    if(f!=Family::Gun){const uint64_t want=f==Family::Launcher?LauncherLocatorType:PlaneLocatorType;
        if(!chosen||type(s,chosen)!=want)return refuse("the file's locator "+hex(chosen)+" is not one of its class any more");}
    else if(!api.gunLocator||!api.destroyLocator)return refuse("no gun locator adapter");
#endif
#ifndef MUTANT_HUMANLOAD_GUN_WEAPON
    // A fixed gun's component asks for its entity resource's FixedGunWeaponId and reads the answer untested (crash sk4).
    if(f==Family::Gun){const auto id=gunWeapon(s,state.resource);
        if(!id)return refuse("the gun's body data or its fixed gun entity resource is not loaded: its weapon id is unknown");
        if(const auto missing=sp::weaponsMissing(s,s.base,{*id});!missing.empty())return refuse("the gun's weapon component would fault (0x293a5c1): "+missing);}
#endif
    // Shell launchers and airplanes: their components' weapon ids were not read (none is asked by their actor code read).
    uint32_t made=0;
    for(uint32_t n=0;n<count;++n){
        const auto p=poolOf(s,state.kind,state.resource);
        if(!p.unit){refuse(p.why);break;}
#ifndef MUTANT_HUMANLOAD_ACTOR_BODIES
        // No body another machine of the unit had (bodypool.h: the reuse moves a body before it is linked).
        {const auto c=bodypool::clear(s,p.unit,api.find,api.destroyBody,[&](const std::string& row){log("HUMANLOAD "+row);},"humanat");
         if(c.room!=bodypool::Room::Ready){refuse(c.why);break;}}
#endif
        size_t slot=p.slots.size();for(size_t i=0;i<p.slots.size();++i)if(!p.live[i]){slot=i;break;}
#ifndef MUTANT_HUMANLOAD_ACTOR_ROOM
        if(slot==p.slots.size()){refuse("the pool of "+std::to_string(p.slots.size())+" is fully occupied after "+std::to_string(made)+" (humanload "+name(state.kind)+" pool N makes a larger one)");break;}
        if(api.find(p.slots[slot].id)){refuse("the free actor's id still resolves");break;}
#else
        if(slot==p.slots.size())slot=0;
#endif
        Owned o=p.slots[slot];
        uint32_t serial=0;
#ifdef MUTANT_HUMANLOAD_ACTOR_SERIAL
        serial=0x77773121u;
#else
        const auto alloc=bodypool::allocateSerial(s,o.id,0x77773121u,as.serialCounter);
        if(!alloc.value){refuse(alloc.why);break;}
        serial=alloc.value;
#endif
        o.serial=serial;
        sp::Vec3 place=at;
        if(spots.size()==count)place=spots[n];
        else if(count>1){const double a=6.283185307179586*double(n)/double(count);place[0]+=6*std::cos(a);place[1]+=6*std::sin(a);}
#ifndef MUTANT_HUMANLOAD_ACTOR_GROUND
        if(api.ground)if(const auto z=api.ground(place[0],place[1],at[2]))place[2]=*z;
#endif
        uint64_t locator=chosen;
        if(f==Family::Gun){
            locator=api.gunLocator(state.resource,place,yaw);
#ifndef MUTANT_HUMANLOAD_GUN_LOCATOR
            if(!locator||type(s,locator)!=GunLocatorType||get<uint64_t>(s,locator+GunLocatorUnit)!=state.resource||get<Uuid>(s,locator+8)!=get<Uuid>(s,locator+sp::LocatorOriginal)
               ||zero(get<Uuid>(s,locator+8))){
                if(locator)api.destroyLocator(locator);refuse("the gun's locator was not made as asked (class, unit resource, OriginalUUID = ObjectUUID): given back");break;}
#endif
            o.locator=locator;o.locatorKey=get<Uuid>(s,locator+8);}
        as.owned.push_back(o);
        auto forget=[&]{as.owned.erase(std::remove_if(as.owned.begin(),as.owned.end(),[&](const Owned& x){return x.actor==o.actor;}),as.owned.end());if(o.locator)api.destroyLocator(o.locator);};
        uint32_t id=game::GameActor::NoActor;bool inserted=false;
        try{inserted=api.insert(o.unit,place,locator,o.serial,id);}catch(const std::exception& e){log(head+"the insertion threw: "+e.what()+"\n");}
        const bool live=get<uint8_t>(s,o.actor+game::GameActor::Live)==1;
#ifndef MUTANT_HUMANLOAD_ACTOR_VERIFY
        if(!inserted||(id&game::GameActor::NoActor)!=o.id||api.find(o.id)!=o.actor||!live||get<uint32_t>(s,o.actor+bodypool::ActorSerial)!=o.serial){
            if(live&&api.release(o.id)&&!api.find(o.id))forget(),refuse("the insertion did not give the expected actor: released at once");
            else if(!live)forget(),refuse("the insertion made no actor");
            else refuse("the insertion did not give the expected actor and its release was not verified: it stays owned for humanrelease");
            break;}
#endif
        // The place and rotation the gun's initializer took from the locator (the file's authored place): set to ours,
        // as the actor's transform setter 0x22f8aa0 writes them (+0x28 three doubles, +0x40 nine floats), read back.
        const float r=yaw*3.14159265f/180,c=std::cos(r),si=std::sin(r);const float rot[9]={c,si,0,-si,c,0,0,0,1};
        api.poke(o.actor+game::GameActor::Place,place.data(),24);api.poke(o.actor+ActorRotation,rot,36);
        sp::Vec3 back{};s.read(o.actor+game::GameActor::Place,back.data(),24);
#ifndef MUTANT_HUMANLOAD_ACTOR_PLACE
        if(back!=place){if(api.release(o.id)&&!api.find(o.id))forget();refuse("the place did not read back: released");break;}
#endif
        if(o.locator){const uint32_t id32=o.id;const uint8_t one=1;api.poke(o.locator+sp::LocatorActorId,&id32,4);api.poke(o.locator+sp::LocatorLive,&one,1);}
        ++made;log(head+"id "+hex(o.id)+" actor "+hex(o.actor)+" at "+std::to_string(place[0])+" "+std::to_string(place[1])+" "+std::to_string(place[2])+" yaw "+std::to_string(yaw)
            +" locator "+hex(locator)+(o.locator?" (its own)":"")+"; body/AI unverified\n");}
    log(head+std::to_string(made)+" of "+std::to_string(count)+" made; owned "+std::to_string(as.owned.size())+"\n");
    return made;
}
bool actorsRelease(const discovery::Sampler& s,std::optional<Kind> kind,ActorState& as,const ActorApi& api,const Log& log){
    if(!api.find||!api.release){log("HUMANLOAD humanrelease refused: no native adapter\n");return false;}
    bool all=true;size_t n=0;
    for(size_t i=as.owned.size();i-->0;){const auto o=as.owned[i];
        if(kind&&o.kind!=*kind)continue;
#ifndef MUTANT_HUMANLOAD_ACTOR_OWNED
        if(api.find(o.id)!=o.actor||rva(s,o.actor)!=actorVtable(family(o.kind))||get<uint64_t>(s,o.actor+game::GameActor::Unit)!=o.unit){
            log("HUMANLOAD humanrelease: id "+hex(o.id)+" no longer names the actor made here: nothing released, forgotten\n");as.owned.erase(as.owned.begin()+std::ptrdiff_t(i));continue;}
#endif
#ifndef MUTANT_HUMANLOAD_ACTOR_SET
        if(const auto why=bodypool::releasable(s,o.actor);!why.empty()){all=false;log("HUMANLOAD humanrelease: id "+hex(o.id)+" NOT released: "+why+"; still owned\n");continue;}
#endif
        if(api.release(o.id)&&!api.find(o.id)&&get<uint8_t>(s,o.actor+game::GameActor::Live,1)==0){
            if(o.locator&&type(s,o.locator)==GunLocatorType&&get<Uuid>(s,o.locator+8)==o.locatorKey){
                const uint32_t none=game::GameActor::NoActor;const uint8_t zero8=0;if(api.poke){api.poke(o.locator+sp::LocatorActorId,&none,4);api.poke(o.locator+sp::LocatorLive,&zero8,1);}
                if(api.destroyLocator)api.destroyLocator(o.locator);}
            as.owned.erase(as.owned.begin()+std::ptrdiff_t(i));++n;}
        else{all=false;log("HUMANLOAD humanrelease: id "+hex(o.id)+" release NOT verified: still owned\n");}}
    log("HUMANLOAD humanrelease: "+std::to_string(n)+" released, "+std::to_string(as.owned.size())+" still owned\n");
    return all;
}
// The type factory (rcx: the type's descriptor; returns the new object). Pinned as muleat pins it; the Xbox build calls
// the descriptor's own size getter, then the same allocation and the constructor at the descriptor's +0x20.
const codepins::Table TypeFactoryPin={{"type factory",0x19f4830,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x44,0x0f,0xb6,0x49,0x04,0x4c},
    {{"xbox",{0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48}}}}};
// The natives the actor adapters call. The Xbox release loads the actor manager from its slot itself and takes the id
// pointer in rdx as the pinned one does, so the same call fits both.
const codepins::Pin InsertPin={"actor insertion",sp::HiggsInsert,{0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}};
const codepins::Pin LookupPin={"actor lookup",game::GameActorManager::ActorById,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}};
const codepins::Pin ReleasePin={"actor release",sp::ActorRelease,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},
    {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57}}}};
const codepins::Table ActorPins={InsertPin,LookupPin,ReleasePin};
const codepins::Table CliffPins={{"Cliff initializer",CliffInit,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x30,0x48},
    {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x41,0x54,0x41,0x55,0x41}}}},InsertPin,LookupPin,ReleasePin};
std::string actorNatives(const discovery::Sampler& s,Family f){
    if(auto why=codepins::check(s,ActorPins);!why.empty())return why;
    auto q=[&](uint64_t r){uint64_t v=0;s.read(s.base+r,&v,8);return v;};
    if(q(unitVtable(f)+0x28)!=s.base+sp::HiggsInsert)return "the unit's insertion (vt[+0x28]) is not the pinned one";
    if(q(actorVtable(f)+0xb8)!=s.base+(f==Family::Gun?GunInit:ShortInit))return "the actor's initializer (vt[+0xb8]) is not the pinned one";
    if(q(actorVtable(f)+0x10)!=s.base+0x22f8aa0)return "the actor's transform setter (vt[+0x10]) is not the pinned one";
    return {};
}
std::string gunLocatorNatives(const discovery::Sampler& s){
    if(auto why=codepins::check(s,TypeFactoryPin);!why.empty())return why;
    uint64_t ctor=0;s.read(s.base+GunLocatorType+0x20,&ctor,8);
    return ctor==s.base+GunLocatorConstructor?std::string():"the gun locator's constructor is not the pinned one";
}
std::string cliffNatives(const discovery::Sampler& s){
    if(auto why=codepins::check(s,CliffPins);!why.empty())return why;
    auto q=[&](uint64_t r){uint64_t v=0;s.read(s.base+r,&v,8);return v;};
    if(q(sp::CliffUnitVtable+0x28)!=s.base+sp::HiggsInsert)return "Cliff's unit insertion (vt[+0x28]) is not the pinned one";
    if(q(CliffActorVtable+0xb8)!=s.base+CliffInit)return "Cliff's initializer (vt[+0xb8]) is not the pinned one";
    return {};
}
std::string cliffLocatorNatives(const discovery::Sampler& s){
    if(auto why=codepins::check(s,TypeFactoryPin);!why.empty())return why;
    uint64_t ctor=0;s.read(s.base+CliffLocatorType+0x20,&ctor,8);
    return ctor==s.base+CliffLocatorConstructor?std::string():"Cliff's locator constructor is not the pinned one";
}
ActorApi nativeActors(discovery::Sampler& s,Family f){
    ActorApi a;
#ifdef _WIN32
    const mod::ImageBase b=s.base;
    if(const auto why=actorNatives(s,f);!why.empty())throw std::runtime_error("the insertion, the actor's initializer or transform setter, the lookup or the release differ from the pinned image: "+why);
    a.find=[b](uint32_t id){const uint64_t m=*reinterpret_cast<uint64_t*>(b+game::GameActorManager::Slot);return m?reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(b+game::GameActorManager::ActorById)(m,id):0;};
    a.release=[b](uint32_t id){const uint64_t m=*reinterpret_cast<uint64_t*>(b+game::GameActorManager::Slot);return m&&reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(b+sp::ActorRelease)(m,&id);};
    a.insert=[&s,b](uint64_t unit,const sp::Vec3& at,uint64_t locator,uint32_t serial,uint32_t& id){
        uint32_t freeId=game::GameActor::NoActor;const uint32_t pool=get<uint32_t>(s,unit+game::GameActorUnit::ActorCount);const uint64_t actors=get<uint64_t>(s,unit+game::GameActorUnit::Actors);
        for(uint32_t i=0;i<pool&&pool<=PoolCeiling&&actors;++i){const uint64_t act=get<uint64_t>(s,actors+8*uint64_t(i));
            if(act&&get<uint8_t>(s,act+game::GameActor::Live,1)==0){freeId=get<uint32_t>(s,act+8,game::GameActor::NoActor)&game::GameActor::NoActor;break;}}
        if(freeId==game::GameActor::NoActor)throw std::runtime_error("machine pool has no free actor at native boundary");
        if(const auto why=bodypool::serialAvailable(s,freeId,serial);!why.empty())throw std::runtime_error("machine serial invalid at native boundary: "+why);
        alignas(16) std::array<uint8_t,0x58> setup{};std::memcpy(setup.data(),&serial,4);std::memcpy(setup.data()+8,at.data(),24);
        const float rotation[9]={1,0,0,0,1,0,0,0,1};std::memcpy(setup.data()+0x20,rotation,36);std::memcpy(setup.data()+0x48,&locator,8);
        return reinterpret_cast<bool(*)(uint64_t,const void*,uint32_t*)>(b+sp::HiggsInsert)(unit,setup.data(),&id);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    a.destroyBody=bodypool::native(s);
    if(f==Family::Gun){
        // The type factory 0x19f4830 (pinned as muleat pins it) with the gun locator's descriptor, whose +0x20 is its constructor.
        if(const auto why=gunLocatorNatives(s);!why.empty())
            throw std::runtime_error("the type factory or the gun locator's constructor differ from the pinned image: "+why);
        const auto wa=sp::nativeWarriors(s);
        a.gunLocator=[b,wa](uint64_t resource,const sp::Vec3& at,float yaw)->uint64_t{
            static uint64_t serial=0;Uuid id{{0x67,0x75,0x6e,0x6c,0x6f,0x63,0x61,0x74}};const uint64_t n=++serial;std::memcpy(id.data()+8,&n,8);
            const uint64_t p=reinterpret_cast<uint64_t(*)(uint64_t)>(b+0x19f4830)(b+GunLocatorType);if(!p)return 0;
            wa.addRef(p);wa.poke(p+8,id.data(),16);wa.poke(p+sp::LocatorOriginal,id.data(),16);wa.poke(p+sp::LocatorPlace,at.data(),24);
            const float r=yaw*3.14159265f/180,c=std::cos(r),si=std::sin(r);const float rot[9]={c,si,0,-si,c,0,0,0,1};wa.poke(p+GunLocatorRotation,rot,36);
            wa.addRef(resource);wa.poke(p+GunLocatorUnit,&resource,8);const uint32_t none=game::GameActor::NoActor;wa.poke(p+sp::LocatorActorId,&none,4);return p;};
        a.destroyLocator=[wa](uint64_t p){wa.release(p);};}
#else
    (void)s;(void)f;throw std::runtime_error("the actor natives need the game (Windows)");
#endif
    return a;
}

// ---- The read-only probe ----
namespace {
constexpr uint64_t WeaponDatabaseSlot=0x7c309a8,WeaponDatabaseCollection=0x270;   // the weapon system's init collection (0x2925410)
struct Hold {std::string text,location;Uuid uuid{};uint64_t scene=0;};
struct Index {std::unordered_map<uint64_t,std::vector<Hold>> where;std::vector<std::pair<uint64_t,std::string>> roots;size_t entries=0,collections=0,scenes=0;};
// The Location and UUID of the entry a reference cell links (empty when none).
bool keyOf(const discovery::Sampler& s,uint64_t ref,std::string& location,Uuid& uuid){
    const Ref r=reference(s,ref);uint64_t at=0;
    if(!r.readable||!r.entry||!rd(s,r.entry,at)||!rd(s,r.entry+al::EntryUuid,uuid))return false;
    location=al::cString(s,at);return !location.empty();
}
// Every object of a collection and of its nested collections (down to MaxNesting), with the path that leads to it.
void nest(const discovery::Sampler& s,Index& x,uint64_t collection,const std::string& path,const std::string& loc,const Uuid& u,uint32_t depth){
    std::vector<uint64_t> all;if(!al::collectionObjects(s,collection,all))return;
    for(size_t k=0;k<all.size();++k){if(!all[k])continue;
        x.where[all[k]].push_back({"object "+std::to_string(k)+" of "+path,loc,u});
        if(depth+1<MaxNesting&&rva(s,all[k])==al::CollectionClass)nest(s,x,all[k],"nested collection "+hex(all[k])+" (object "+std::to_string(k)+" of "+path+")",loc,u,depth+1);}
}
Index index(const discovery::Sampler& s){
    Index x;uint64_t M=0,buckets=0;uint32_t size=0;
    if(rd(s,s.base+al::StreamSlot,M)&&M&&rd(s,M+al::StreamMap,buckets)&&rd(s,M+al::StreamMapSize,size)&&buckets&&size<=(1u<<20))
        for(uint32_t b=0;b<size;++b){uint32_t hash=0;int32_t n=0;uint64_t list=0;const uint64_t bucket=buckets+uint64_t(b)*al::BucketSize;
            if(!s.readOnce(bucket,&hash,4)||!hash||!rd(s,bucket+al::BucketCount,n)||n<=0||n>4096||!rd(s,bucket+al::BucketEntries,list)||!list)continue;
            for(int32_t i=0;i<n;++i){uint64_t entry=0,object=0,at=0;Uuid u{};
                if(!rd(s,list+8*uint64_t(i),entry)||!entry||!rd(s,entry+al::EntryObject,object)||!object)continue;
                ++x.entries;rd(s,entry,at);rd(s,entry+al::EntryUuid,u);const std::string loc=al::cString(s,at);
                const std::string key="entry "+hex(entry)+" Location \""+loc+"\" UUID "+text(u);
                x.where[object].push_back({"the object of "+key,loc,u});x.roots.push_back({object,"\""+loc+"\" "+text(u)});
                if(rva(s,object)!=al::CollectionClass)continue;
                ++x.collections;nest(s,x,object,"collection "+hex(object)+", "+key,loc,u,0);}}
    // The weapon system's own database (its init walks *(*(image+0x7c309a8)+0x270) and its nested collections).
    {uint64_t root=0,db=0;
     if(rd(s,s.base+WeaponDatabaseSlot,root)&&root&&rd(s,root+WeaponDatabaseCollection,db)&&db&&rva(s,db)==al::CollectionClass)
         nest(s,x,db,"the weapon system's database collection "+hex(db)+" (*(*(image+0x7c309a8)+0x270))",std::string(),Uuid{},0);}
    for(uint64_t scene:al::registeredScenes(s)){
        ++x.scenes;Uuid own{},original{};rd(s,scene+al::SceneUuid,own);rd(s,scene+al::SceneOriginal,original);
        std::string loc;Uuid u{};const bool keyed=keyOf(s,scene+al::SceneObjects,loc,u);
        for(auto [off,what]:{std::pair<uint64_t,const char*>{0x80,"instance"},{0x140,"non-streaming"}}){
            uint64_t c=0;std::vector<uint64_t> all;if(!rd(s,scene+off,c)||!c||!al::collectionObjects(s,c,all))continue;
            for(size_t k=0;k<all.size();++k)if(all[k])x.where[all[k]].push_back({std::string("object ")+std::to_string(k)+" of the "+what+" collection (+"+hex(off)+") of scene "+hex(scene)
                +" UUID "+text(own)+" original "+text(original)+"; its objects reference (+0x158): "+al::referenceText(s,scene+al::SceneObjects),keyed?loc:std::string(),u,scene});}}
    return x;
}
// Each object the streaming map's entries hold (directly or in nested collections), with the first entry Location naming it.
std::unordered_map<uint64_t,std::string> locationsOf(const discovery::Sampler& s){
    std::unordered_map<uint64_t,std::string> out;
    for(const auto& [o,hs]:index(s).where)for(const auto& h:hs)if(!h.location.empty()){out.emplace(o,h.location);break;}
    return out;
}
}
void scene(const discovery::Sampler& s,const Command& c,bool thread,const std::vector<std::pair<uint64_t,std::string>>& extra,const Log& log){
    const std::string head=std::string("HUMANSCENE ")+(c.kind?name(*c.kind):hex(c.address).c_str())+": ";
    if(!thread){log(head+"refused: not on the game thread\n");return;}
    std::vector<std::pair<uint64_t,std::string>> targets=extra;std::vector<uint64_t> key;   // key: searched for referrers when unheld
    auto add=[&](uint64_t o,const std::string& what,bool important=false){if(!o)return;
        if(std::none_of(targets.begin(),targets.end(),[&](const auto& t){return t.first==o;}))targets.push_back({o,what});
        if(important)key.push_back(o);};
    std::ostringstream out;
    const auto units=sp::readUnits(s,s.base);const auto t=sp::weaponTables(s,s.base);
    if(c.kind){
        for(const auto& u:units){
            const bool higgs=u.vtable==sp::HiggsUnitVtable,cliff=u.vtable==sp::CliffUnitVtable,mule=u.vtable==game::DSMuleGameActorUnit::Vtable&&get<uint8_t>(s,u.resource+MuleTypeOffset,0xff)>=3;
            const Family want=family(*c.kind);const bool other=u.vtable==GunUnitVtable||u.vtable==LauncherUnitVtable||u.vtable==PlaneUnitVtable;
            if(want==Family::Higgs?!higgs:want==Family::Cliff?!cliff:want==Family::Soldier?!(cliff||mule):!other)continue;
            const std::string who=higgs?"Higgs":cliff?"Cliff":mule?"MuleType "+std::to_string(get<uint8_t>(s,u.resource+MuleTypeOffset)):u.vtable==GunUnitVtable?"fixed gun":u.vtable==LauncherUnitVtable?"shell launcher":"airplane";
            out<<head<<who<<" unit "<<hex(u.address)<<" pool "<<u.pool<<" live "<<u.live<<" resource "<<hex(u.resource)<<" UUID "<<text(u.uuid)<<"; body data stream (R+0x38): "<<al::referenceText(s,u.resource+game::BtUnitResource::Body)<<"\n";
            add(u.resource,who+" unit resource",true);
            const uint64_t body=sp::bodyData(s,u.resource);add(body,who+" body data");add(get<uint64_t>(s,body+game::BtUnitResource::Body),who+" body entity resource");
            if(mule){add(get<uint64_t>(s,u.resource+sp::MuleConfig),who+" config (+0x60)");add(get<uint64_t>(s,u.resource+sp::MuleUnitConfig),who+" unit config (+0x68)");add(get<uint64_t>(s,u.resource+sp::MuleLowLod),who+" low-LOD data (+0x70)");}
            uint64_t actors=0;rd(s,u.address+game::GameActorUnit::Actors,actors);
            // The live actors' locators (a pool of 36 or 128 airplanes: the first eight live ones), and what the locator
            // names at +0xb0: Higgs's and Cliff's config, an airplane's EntityResource, a launcher's ShellResource.
            {uint32_t shown=0;
             for(uint32_t i=0;i<u.pool&&i<4096&&shown<8&&!mule;++i){const uint64_t a=get<uint64_t>(s,actors+8*uint64_t(i));
#ifndef MUTANT_HUMANLOAD_SCENE_LIVE
                if(u.pool>8&&!get<uint8_t>(s,a+game::GameActor::Live))continue;
#endif
                ++shown;const uint64_t loc=get<uint64_t>(s,a+game::GameActor::Locator);
                add(loc,who+" actor "+std::to_string(i)+"'s locator (+0x18)");
                add(get<uint64_t>(s,loc+HiggsLocatorConfig),who+" actor "+std::to_string(i)+"'s locator's +0xb0 (config, EntityResource or ShellResource)");
                if(higgs)add(get<uint64_t>(s,a+HiggsActorConfig),"Higgs actor "+std::to_string(i)+"'s config (+0x180)");}
             if(!mule)out<<head<<who<<": "<<shown<<" actor locator(s) read"<<(u.pool>8?" (live actors only)":"")<<"\n";}
            if(t.read)for(uint8_t id:weaponIds(s,higgs?Kind::Higgs:cliff?Kind::Cliff:Kind::Soldier,mule?get<uint64_t>(s,u.resource+sp::MuleConfig):0)){
                if(!id)continue;
                const uint64_t w=find(t.weapons,id);
                add(w,std::string("weapon parameter ")+hex(id)+" ("+sp::weaponName(id)+")",true);add(get<uint64_t>(s,w+sp::ParameterEntity),std::string("weapon ")+hex(id)+"'s entity resource (+0x80)");}}
        if(targets.empty())out<<head<<"no "<<name(*c.kind)<<" unit is loaded here: run it inside replay "<<replayOf(*c.kind)<<"\n";}
    else add(c.address,"the given object",true);
    const Index x=index(s);
    out<<head<<"read only; streaming map: "<<x.entries<<" loaded entries, "<<x.collections<<" collections; "<<x.scenes<<" registered scenes; "<<targets.size()<<" object(s)\n";
    std::vector<std::pair<std::string,Uuid>> candidates;
    auto candidate=[&](const Hold& h){if(!h.location.empty()&&std::none_of(candidates.begin(),candidates.end(),[&](const auto& c){return c.first==h.location&&c.second==h.uuid;}))candidates.push_back({h.location,h.uuid});};
    auto holders=[&](uint64_t o,const std::string& indent){
        auto it=x.where.find(o);if(it==x.where.end()){out<<indent<<"held by no loaded collection or scene\n";return false;}
        for(const auto& h:it->second){out<<indent<<h.text<<"\n";candidate(h);
            if(h.scene){auto sc=x.where.find(h.scene);
                if(sc!=x.where.end())for(const auto& f:sc->second)out<<indent<<"  the Scene object "<<hex(h.scene)<<" is "<<f.text<<"\n";
                else out<<indent<<"  the Scene object "<<hex(h.scene)<<" is in no loaded collection\n";}}
        return true;};
    std::vector<uint64_t> unheld;
    for(const auto& [o,what]:targets){Uuid u{};rd(s,o+8,u);
        out<<head<<what<<" "<<hex(o)<<" class "<<hex(rva(s,o))<<" type "<<hex(type(s,o))<<" UUID(+0x8) "<<text(u)<<" references "<<refs(s,o)<<"\n";
        if(!holders(o,head+"  "))if(std::find(key.begin(),key.end(),o)!=key.end())unheld.push_back(o);}
    // Who references an object no collection lists (a unit resource is a locator's or a territory's reference).
    if(!unheld.empty()){
        std::unordered_map<uint64_t,std::vector<uint64_t>> refs;size_t scanned=0;
        for(const auto& [o,h]:x.where){if(++scanned>ScanObjects)break;std::array<uint64_t,ScanBytes/8> q{};
            if(!s.readOnce(o,q.data(),sizeof q))continue;
            for(uint64_t v:q)if(std::find(unheld.begin(),unheld.end(),v)!=unheld.end()&&v!=o&&refs[v].size()<8&&std::find(refs[v].begin(),refs[v].end(),o)==refs[v].end())refs[v].push_back(o);}
        out<<head<<"referrers: "<<std::min(scanned,size_t(ScanObjects))<<" held objects scanned ("<<ScanBytes<<" bytes each)\n";
        for(uint64_t v:unheld){
            out<<head<<"objects referencing "<<hex(v)<<": "<<refs[v].size()<<"\n";
            for(uint64_t r:refs[v]){Uuid u{};rd(s,r+8,u);out<<head<<"  "<<hex(r)<<" class "<<hex(rva(s,r))<<" type "<<hex(type(s,r))<<" UUID "<<text(u)<<"\n";holders(r,head+"    ");}}}
    // humanscene KIND weapons: the objects still unheld, looked for by references from every loaded entry's object (its
    // first ScanBytes, the arrays those name, a collection's objects), DeepLevels down and DeepObjects at most; each found
    // one is named with the entry the walk started from and the classes on the way (the file whose objects reach it).
    if(c.deep&&!unheld.empty()){
        struct Step {uint64_t from;uint32_t root,depth;};
        std::unordered_map<uint64_t,Step> seen;std::deque<uint64_t> todo;std::unordered_map<uint64_t,uint64_t> found;
        for(uint32_t i=0;i<x.roots.size();++i)if(seen.emplace(x.roots[i].first,Step{0,i,0}).second)todo.push_back(x.roots[i].first);
        auto isTarget=[&](uint64_t v){return std::find(unheld.begin(),unheld.end(),v)!=unheld.end();};
        while(!todo.empty()&&seen.size()<DeepObjects&&found.size()<unheld.size()){
            const uint64_t o=todo.front();todo.pop_front();const Step st=seen[o];
            std::vector<uint64_t> next;
            if(rva(s,o)==al::CollectionClass)al::collectionObjects(s,o,next);
            else{std::array<uint64_t,ScanBytes/8> q{};if(!s.readOnce(o,q.data(),sizeof q))continue;
                for(size_t i=0;i<q.size();++i){next.push_back(q[i]);
#ifndef MUTANT_HUMANLOAD_DEEP_ARRAY
                    const uint32_t n=uint32_t(q[i]),cap=uint32_t(q[i]>>32);
                    if(i+1<q.size()&&n&&n<=cap&&cap<=65536&&q[i+1]&&!(q[i+1]&7)){std::vector<uint64_t> a(std::min<uint32_t>(n,DeepArray));
                        if(s.readOnce(q[i+1],a.data(),a.size()*8))next.insert(next.end(),a.begin(),a.end());}
#endif
                }}
            for(uint64_t v:next){if(!v||(v&7)||v==o)continue;
                if(isTarget(v)&&!found.count(v))found[v]=o;
                if(st.depth+1>=DeepLevels||seen.count(v)||!type(s,v))continue;
                seen.emplace(v,Step{o,st.root,st.depth+1});todo.push_back(v);}}
        out<<head<<"deep walk: "<<x.roots.size()<<" loaded entries, "<<seen.size()<<" objects visited ("<<DeepLevels<<" levels, arrays up to "<<DeepArray<<")\n";
        for(uint64_t v:unheld){auto it=found.find(v);
            if(it==found.end()){out<<head<<"deep: "<<hex(v)<<" reached from no loaded entry\n";continue;}
            std::string chain;uint64_t o=it->second;const Step root=seen[o];
            for(uint32_t k=0;o&&k<=DeepLevels;++k){Uuid u{};rd(s,o+8,u);chain=hex(rva(s,o))+" "+text(u)+(chain.empty()?std::string():" > "+chain);o=seen[o].from;}
            out<<head<<"deep: "<<hex(v)<<" reached from entry "<<x.roots[root.root].second<<" at depth "<<root.depth+1<<": "<<chain<<" > it\n";}}
    for(const auto& [loc,u]:candidates)out<<head<<"humanload candidate "<<loc<<" "<<text(u)<<"\n";
    if(c.kind)out<<head<<"next: humanload "<<name(*c.kind)<<" LOCATION UUID32 ... (the candidate lines that hold the unit resource and the weapon parameters) in a settled open world\n";
    log(out.str());
}

CliffApi nativeCliff(discovery::Sampler& s){
    CliffApi a;
#ifdef _WIN32
    const mod::ImageBase b=s.base;
    if(const auto why=cliffNatives(s);!why.empty())throw std::runtime_error("Cliff's insertion, initializer, lookup or release differ from the pinned image: "+why);
    a.find=[b](uint32_t id){const uint64_t m=*reinterpret_cast<uint64_t*>(b+game::GameActorManager::Slot);return m?reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(b+game::GameActorManager::ActorById)(m,id):0;};
    a.release=[b](uint32_t id){const uint64_t m=*reinterpret_cast<uint64_t*>(b+game::GameActorManager::Slot);return m&&reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(b+sp::ActorRelease)(m,&id);};
    a.insert=[&s,b](uint64_t unit,const sp::Vec3& at,uint64_t locator,uint32_t serial,uint32_t& id){
        uint32_t freeId=game::GameActor::NoActor;const uint32_t pool=get<uint32_t>(s,unit+game::GameActorUnit::ActorCount);const uint64_t actors=get<uint64_t>(s,unit+game::GameActorUnit::Actors);
        for(uint32_t i=0;i<pool&&pool<=PoolCeiling&&actors;++i){const uint64_t act=get<uint64_t>(s,actors+8*uint64_t(i));
            if(act&&get<uint8_t>(s,act+game::GameActor::Live,1)==0){freeId=get<uint32_t>(s,act+8,game::GameActor::NoActor)&game::GameActor::NoActor;break;}}
        if(freeId==game::GameActor::NoActor)throw std::runtime_error("Cliff pool has no free actor at native boundary");
        if(const auto why=bodypool::serialAvailable(s,freeId,serial);!why.empty())throw std::runtime_error("Cliff serial invalid at native boundary: "+why);
        // The base setup (0x58 bytes): unique serial +0, position +8, rotation +0x20, locator +0x48 (the file's or his own).
        alignas(16) std::array<uint8_t,0x58> setup{};std::memcpy(setup.data(),&serial,4);std::memcpy(setup.data()+8,at.data(),24);
        const float rotation[9]={1,0,0,0,1,0,0,0,1};std::memcpy(setup.data()+0x20,rotation,36);std::memcpy(setup.data()+0x48,&locator,8);
        return reinterpret_cast<bool(*)(uint64_t,const void*,uint32_t*)>(b+sp::HiggsInsert)(unit,setup.data(),&id);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    a.destroyBody=bodypool::native(s);
    // His own locator (humanload.h, live mx2): the type factory 0x19f4830 with DSCliffGameActorLocator (constructor
    // 0x2fac750 in its descriptor's +0x20), counted once (the mod's reference), a new id as ObjectUUID and OriginalUUID,
    // his place, the file's config (counted) and a copy of the file's battle point at his place (never freed).
    if(cliffLocatorNatives(s).empty()){
        const auto wa=sp::nativeWarriors(s);
        a.locator=[b,wa](const sp::Vec3& at,uint64_t file)->uint64_t{
            if(!file)return 0;
            static uint64_t serial=0;Uuid id{{0x63,0x6c,0x69,0x66,0x66,0x6c,0x6f,0x63}};const uint64_t n=++serial;std::memcpy(id.data()+8,&n,8);
            const uint64_t p=reinterpret_cast<uint64_t(*)(uint64_t)>(b+0x19f4830)(b+CliffLocatorType);if(!p)return 0;
            wa.addRef(p);wa.poke(p+8,id.data(),16);wa.poke(p+sp::LocatorOriginal,id.data(),16);wa.poke(p+sp::LocatorPlace,at.data(),24);
            const uint64_t config=*reinterpret_cast<const uint64_t*>(file+CliffLocatorConfig);if(config){wa.addRef(config);wa.poke(p+CliffLocatorConfig,&config,8);}
            if(const uint64_t point0=*reinterpret_cast<const uint64_t*>(file+CliffLocatorBattlePoint)){
                auto* copy=new (std::align_val_t(16)) uint8_t[BattlePointSize]();std::memcpy(copy,reinterpret_cast<const void*>(point0),BattlePointSize);
                const uint32_t count=StandInReferences;std::memcpy(copy+sp::RefCount,&count,4);
                std::memcpy(copy+BattlePointPlace,at.data(),24);std::memset(copy+BattlePointTarAreas,0,16);
                const uint64_t point=reinterpret_cast<uint64_t>(copy);wa.poke(p+CliffLocatorBattlePoint,&point,8);}
            const uint32_t none=game::GameActor::NoActor;wa.poke(p+sp::LocatorActorId,&none,4);return p;};
        a.destroyLocator=[wa](uint64_t p){wa.release(p);};}
#else
    (void)s;throw std::runtime_error("Cliff's natives need the game (Windows)");
#endif
    return a;
}
Api native(discovery::Sampler& s){
    Api api;
#ifdef _WIN32
    const mod::ImageBase base=s.base;
    // Mod-owned and never freed: a fresh handle cell and Location String per file per load. The engine copies the
    // String into its entry with one more reference on this text (0x190adf0), so the text must outlive any entry;
    // the count starts high enough that the engine's releases never free it.
    api.storage=[](Kind,size_t,const std::string& location){
        struct Block {uint64_t cell;uint64_t handle[2];struct {const char* text;uint32_t hash,pad;} key;struct {uint32_t count,hash,length,capacity;char text[MaxLocation];} string;};
        auto* b=new Block{};
        b->string.count=0x10000000;b->string.hash=0xffffffff;b->string.length=uint32_t(location.size());b->string.capacity=uint32_t(MaxLocation);
        std::memcpy(b->string.text,location.data(),std::min(location.size(),size_t(MaxLocation-1)));
        b->key.text=b->string.text;b->key.hash=0xffffffff;b->cell=reinterpret_cast<uint64_t>(&b->handle[0]);
        return Storage{reinterpret_cast<uint64_t>(&b->cell),reinterpret_cast<uint64_t>(&b->key)};};
    auto manager=[base]{return *reinterpret_cast<uint64_t*>(base+al::StreamSlot);};
    api.link=[base,manager](uint64_t ref,uint64_t location,const Uuid& target){
        alignas(16) uint8_t key[16];std::copy(target.begin(),target.end(),key);
        reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,const uint8_t*)>(base+al::StreamLinkFn)(manager(),ref,location,key);};
    api.request=[base,manager](uint64_t ref,uint8_t level){reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t)>(base+al::StreamAskFn)(manager(),ref,level);};
    api.unlink=[base,manager](uint64_t ref){reinterpret_cast<void(*)(uint64_t,uint64_t)>(base+al::StreamUnlinkFn)(manager(),ref);};
    api.poke32=[](uint64_t at,uint32_t value){*reinterpret_cast<uint32_t*>(at)=value;};
    api.allocate=[](size_t n){auto* p=new (std::align_val_t(16)) uint8_t[n]();return reinterpret_cast<uint64_t>(p);};   // never freed
    api.write=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    api.units=sp::nativeWarriors(s);   // throws when its prologues differ from the pinned image
#else
    (void)s;
#endif
    return api;
}
}
