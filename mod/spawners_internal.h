#pragma once
#include "image.h"
// What the parts of spawners.cpp share (spawners.h is the interface): the guarded readers, the pool and unit views,
// and the helpers one part defines and another uses. Internal to the spawners_*.cpp files.
#include "spawners.h"
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace mod::spawners::detail {
template<class T> T get(const discovery::Sampler& s,uint64_t at,T fallback=T{}){T v{};return s.read(at,&v,sizeof v)?v:fallback;}
constexpr uint64_t SceneVtable=0x3d161d0,ArenaCollectionVtable=0x3ba7b40,BodyDataVtable=0x3cfbc38;
constexpr uint64_t CatcherSlots=0x250,CatcherSlotArray=0x258,CatcherSlotSize=0x38,CatcherSlotActor=0x28;
struct BossPool { uint64_t unit=0; uint32_t first=0; std::vector<uint64_t> actors; std::vector<uint32_t> live; };
struct TitanPathNow { uint64_t path=0; std::vector<uint64_t> nodes; std::vector<Vec3> places; std::string why; };
struct WarriorPool {Unit unit;std::vector<uint64_t> actors;std::vector<uint32_t> ids;std::vector<uint8_t> live;uint64_t config=0,variation=0;};
template<class T> std::string field(const discovery::Sampler& s,uint64_t at){T v{};if(!at||!s.read(at,&v,sizeof v))return "unknown";std::ostringstream o;o<<+v;return o.str();}
struct WarriorUnits { uint64_t unit=0;uint32_t sameUuid=0,pool=0,live=0; };
enum class SlotNow:uint8_t {Kept,Restorable,Unheld,Other,Unreadable,Gone};
struct HiggsUnitWaiting:std::runtime_error {using std::runtime_error::runtime_error;};
struct HiggsSlot { uint64_t actor=0;uint32_t id=game::GameActor::NoActor;uint8_t live=0; };
struct HiggsPool { WarriorUnits units;std::vector<HiggsSlot> slots;
    const HiggsSlot* free()const{for(const auto& x:slots)if(!x.live)return &x;return nullptr;}
    const HiggsSlot* alive()const{for(const auto& x:slots)if(x.live)return &x;return nullptr;}
    const HiggsSlot* of(uint64_t actor)const{for(const auto& x:slots)if(x.actor==actor)return &x;return nullptr;}
    uint32_t live()const{uint32_t n=0;for(const auto& x:slots)n+=x.live;return n;} };
double distance(const Vec3& a,const Vec3& b);
std::string text(const Vec3& v);
std::string hex(uint64_t v);
bool finite(const Vec3& v);
bool typeOk(unsigned t);
std::optional<uint32_t> whole(const std::string& w,uint32_t most);
std::optional<double> number(const std::string& w);
bool ofType(const Territory& t,uint8_t type,bool movableOnly);
std::string room(const discovery::Sampler& s,const Command& c,uint8_t type,std::vector<uint64_t> held,const Log& log);
bool has(const std::vector<uint32_t>& ids,uint32_t id);
std::array<uint8_t,16> uuidAt(const discovery::Sampler& s,uint64_t at);
uint64_t rvaOf(const discovery::Sampler& s,mod::ImageBase base,uint64_t object);
uint32_t refs(const discovery::Sampler& s,uint64_t object);
std::string sceneText(const discovery::Sampler& s,mod::ImageBase base,uint64_t record);
std::string keptText(const Kept& k);
int64_t unitFree(const discovery::Sampler& s,mod::ImageBase base,const Kept& k);
std::optional<BossPool> bossPool(const discovery::Sampler& s,mod::ImageBase base,const Kept& k);
bool arenaDataOnly(const discovery::Sampler& s,mod::ImageBase base,const Kept& k,const BossPool& pool);
bool bodyLoaded(const discovery::Sampler& s,mod::ImageBase base,uint64_t resource);
bool heldNow(const discovery::Sampler& s,mod::ImageBase base,const FarState& state,uint64_t object);
const char* slotName(const Kept& k,const ParamLink& l);
bool slotOwned(const discovery::Sampler& s,mod::ImageBase base,const FarState& state,const Kept& k,const ParamLink& l);
void restoreLinks(const discovery::Sampler& s,mod::ImageBase base,FarState& state,Kept& k,const FarApi& api,const Log& log);
bool noCatcherLinks(const discovery::Sampler& s,const BossPool& pool);
TitanPathNow titanPathNow(const discovery::Sampler& s,mod::ImageBase base);
Vec3 plus(const Vec3& a,const Vec3& b);
bool pathTaken(const FarState& st);
void movePath(const discovery::Sampler& s,mod::ImageBase base,const Kept& k,const Vec3& from,const Vec3& to,PathMode mode,const FarState& st,const FarApi& api,PathMove& m,const Log& log);
void pathBack(const discovery::Sampler& s,mod::ImageBase base,const PathMove& m,const FarApi& api,const Log& log);
bool fightOf(const discovery::Sampler& s,mod::ImageBase base,uint32_t id,uint64_t& entity,uint8_t& type);
std::vector<std::pair<std::string,Far*>> farFights(FarState& st);
uint64_t holdRoute(const HoldApi& api,int block);
void putBack(const discovery::Sampler& s,mod::ImageBase base,const FarApi& farApi,const Far& f,const Log& log);
bool keyedDrop(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const FarApi& farApi,FarState& state,const Log& log);
std::string recordText(const discovery::Sampler& s,uint64_t rec);
uint64_t tableType(const discovery::Sampler& s,mod::ImageBase base,uint64_t vt);
WarriorPool warriorPool(const discovery::Sampler& s,mod::ImageBase base,uint64_t resource);
uint32_t warriorFree(const WarriorPool& p);
void warriorPath(const discovery::Sampler& s,mod::ImageBase base,uint64_t path);
std::string pointerField(const discovery::Sampler& s,uint64_t at);
std::string fullUuid(const discovery::Sampler& s,uint64_t at);
void releaseOwned(const discovery::Sampler& s,mod::ImageBase base,const MuleApi& api,const WarriorOwned& o);
std::optional<std::vector<uint8_t>> byteArray(const discovery::Sampler& s,uint64_t at);
std::string idsText(const std::vector<uint8_t>& ids);
std::string unknownWeapon(const std::vector<uint8_t>& ids,const WarriorNeeds& n);
std::string actorWeapons(const discovery::Sampler& s,uint64_t actor,const WarriorNeeds& needs,const std::function<void(uint64_t,const void*,size_t)>& poke);
bool holdUnrealized(const discovery::Sampler& s,uint64_t actor,const std::function<void(uint64_t,const void*,size_t)>& poke);
std::string badActor(const discovery::Sampler& s,const WarriorPool& pool,uint64_t actor);
std::string weaponText(uint16_t id);
uint64_t weaponFind(const std::vector<std::pair<uint16_t,uint64_t>>& table,uint16_t id);
std::string entityComponentsBad(const discovery::Sampler& s,mod::ImageBase base,uint64_t entity);
std::string entityText(const discovery::Sampler& s,mod::ImageBase base,uint64_t entity);
std::string streamedBad(const discovery::Sampler& s,mod::ImageBase base,uint64_t loaded,uint64_t held);
bool warriorUnits(const discovery::Sampler& s,mod::ImageBase base,uint64_t resource,const std::array<uint8_t,16>& uuid,WarriorUnits& out);
bool imageObject(const discovery::Sampler& s,mod::ImageBase base,uint64_t object);
bool heldWarrior(const discovery::Sampler& s,mod::ImageBase base,const KeptWarrior& k,uint64_t object);
bool slotOwner(const discovery::Sampler& s,mod::ImageBase base,const KeptWarrior& k,const WarriorSlot& l);
SlotNow slotNow(const discovery::Sampler& s,mod::ImageBase base,const KeptWarrior& k,const WarriorSlot& l,uint64_t& now);
std::string slotText(const discovery::Sampler& s,mod::ImageBase base,const KeptWarrior& k,const WarriorSlot& l);
bool weaponHeld(const KeptWarrior& k,uint64_t object);
bool weaponHold(const discovery::Sampler& s,mod::ImageBase base,KeptWarrior& k,const WarriorApi& api,uint64_t object,const std::string& what);
uint32_t weaponRefs(const discovery::Sampler& s,mod::ImageBase base,KeptWarrior& k,const WarriorApi& api,uint64_t owner,const std::string& what,std::initializer_list<uint64_t> offsets,std::initializer_list<uint64_t> arrays);
uint32_t weaponCount(const std::vector<std::pair<uint16_t,uint64_t>>& table,uint64_t object);
const std::vector<std::pair<uint16_t,uint64_t>>& weaponTableOf(const WeaponTables& t,const KeptWeapon& w);
std::string weaponKind(const KeptWeapon& w);
const char* streamText(int stream);
void higgsRequire(bool yes,const std::string& why);
HiggsPool higgsPool(const discovery::Sampler& s,mod::ImageBase b,const KeptWarrior& k);
void higgsSame(const discovery::Sampler& s,mod::ImageBase b,const KeptHiggs& h,bool slots);
void higgsHold(const discovery::Sampler& s,mod::ImageBase b,KeptHiggs& h,const HiggsApi& api,uint64_t object,const std::string& what,uint64_t owner=0,uint64_t at=0);
void higgsArray(const discovery::Sampler& s,mod::ImageBase b,KeptHiggs& h,const HiggsApi& api,uint64_t owner,uint64_t offset,bool pointers);
void higgsSetSlot(const discovery::Sampler& s,const WarriorApi& api,uint64_t at,uint64_t object);
void higgsBody(const discovery::Sampler& s,mod::ImageBase b,uint64_t resource);
void higgsLocatorGone(const discovery::Sampler& s,mod::ImageBase b,WarriorOwned& o,const HiggsApi& api);
void higgsPrivateUnitGone(const discovery::Sampler& s,mod::ImageBase b,WarriorOwned& o,const HiggsApi& api);
void higgsReleaseOne(const discovery::Sampler& s,mod::ImageBase b,WarriorOwned& o,const HiggsApi& api);
void higgsReleaseOwned(const discovery::Sampler& s,mod::ImageBase b,HiggsState& state,const HiggsApi& api);
size_t higgsUnitsWaiting(const discovery::Sampler& s,const HiggsState& state,const HiggsApi& api);
void check(discovery::Sampler& s,uint64_t rva,std::initializer_list<uint8_t> want,const char* what);
// The lab's Higgs verbs (spawners_lab.cpp, lab builds only): keep, kept, restore, drop.
bool higgsLabVerb(Verb);
void higgsLab(const discovery::Sampler&,mod::ImageBase base,const Command&,HiggsState&,const HiggsApi&,const Log&,const char* name);
}
