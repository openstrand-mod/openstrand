#pragma once
// The game's own scenery (ruins, MULE camp tents, fences, wrecks, rocks) standing where a job wants it, in this game only.
// A piece is one of the game's prefab files, named by its Location and UUID (sceneykinds.h lists them; nothing of a file is
// in this repository). Three steps, each checked before the next (game_offsets.md, "Scenery at will"):
//   1. the file is asked for with a streaming reference of the mod's own, and kept loaded while a piece of it stands;
//   2. the game's own empty entity for this (DynamicPrefabEntity, pe_dynamic_prefab) is spawned at the place;
//   3. the game's own function fills it: every mesh into the picture, every collision body into the physics. It puts every
//      part at the piece's own place; the few files that shift a part from there get that part put right after it.
// A piece goes the way the game's own do: its entity is removed, which takes its meshes and bodies out, and only a while
// after the last piece of a file is gone is the file let go.
// Set is pure (what is wanted against what stands); the game's side is Api.
#include "gamelayout.h"
#include "arenaplan.h"
#include "discovery.h"
#include "entityspawn.h"
#include "gamefile.h"
#include "puppet.h"
#include "scenerykinds.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace mod::scenery {
using arenaplan::Uuid;
constexpr uint64_t FillFn=0x22e78f0,TeleportFn=0x235a010;                       // fill the entity; put it elsewhere with all it has
constexpr uint64_t EntityVtable=0x3cf9868,PrefabVtable=0x3ba7970,DsPrefabVtable=0x3e207b8,RenderWorld=0x578c130,RenderWorldVtable=0x3c0e780,
    PhysicsWorld=0x578c140,PhysicsWorldVtable=0x3bdb328;
constexpr uint64_t PrefabCollection=0x20,HeldPrefab=0x330,Meshes=0x338,MeshArray=0x340,Bodies=0x348,BodyArray=0x350,BodyIndex=0x70,Layers=0x358,LayerArray=0x360,BodyVtable=0x3bdde88,SetLayerSlot=0x68,SetLayer=0x1c46690;
// Of the prefab's own objects, and what puts a mesh or a body somewhere else.
constexpr uint64_t MeshVtable=0x3bbcf28,DsMeshVtable=0x3e20448,AnimatedMeshVtable=0x3bab6e8,TriggerVtable=0x3bd7510,NestedVtable=0x3ba7840,NodePlace=0x20,MeshResource=0xd0,NestedPrefab=0xb0,BodyResource=0x30,BodyPlace=0x98,SetNodePlace=0x1e0b020,MeshMovedSlot=0x68,MeshMoved=0x1b19cd0,
    SetBodyPlaceSlot=0xb0,SetBodyPlace=0x1c46ee0;
// A mesh by itself (a crystal, a statue, a thing somebody holds) has no prefab. It gets one of our own, with nothing in it but that mesh: these members are all that the game's function
// reads of one (0x22e78f0: the collection, how many it holds and where, each one's class and the mesh it draws), and it counts its references on it like on its own.
constexpr uint64_t LodMeshVtable=0x3bbc630,StaticMeshVtable=0x3bbce58,MultiMeshVtable=0x3bbc868,References=0x18,PrefabSize=0x28,CollectionSize=0x48,MeshSize=0x200;constexpr uint32_t KeptReferences=1u<<20;
// From how far a mesh is seen: of a LodMeshResource the last distance, and of each of its parts (its mesh first) the one it begins at; a MultiMeshResource has a list of meshes.
constexpr uint64_t LodFar=0x80,LodParts=0x88,LodList=0x90,LodPart=0x20,LodFrom=0x8,MultiParts=0x80,MultiList=0x88;constexpr float DrawnMost=4000;
// The game builds the ground its enemies walk on while it runs, in tiles, from every solid body there is; a tile built before a
// piece came does not have it (live pth3: MULEs walked into a wall and stayed there). This marks the tiles under a box to be built again,
// as the game's own structures do.
constexpr uint64_t MarkGroundFn=0x1d71960,AiManager=game::AIManagerGame::Slot,AiManagerVtable=0x3f24178,NavBuilder=0x30,NavBuilderVtable=0x3c0f360,NavTypes=0x130;
constexpr double MarkMetres=200,MarkMost=1000;                                 // one call's box at most; a larger piece than this is no piece
constexpr uint32_t NoTouch=0x7f;                                               // the layer the game itself gives an invisible one's bodies
constexpr uint64_t ShowPartsFn=0x22e9040,ShowParts=0x22e8840;                  // (entity, whether its meshes are drawn): hidden, its bodies go to NoTouch; the first holds the entity's lock around the second. The entity's own SetVisible does nothing to one that was filled this way (live sh2)
constexpr const char* EmptyPath="ds/entities/gimmick/pe_dynamic_prefab";
constexpr const char* EmptyUuid="18763fa727ce4e719a3cfa58993b4a76";
using gamefile::parseUuid;
using gamefile::goodLocation;
// Rows right, forward, up; yaw 0 north, 90 east; tilt: its front up. middle: this point of the piece comes to `at`.
puppet::Transform placed(const std::array<double,3>& at,float yaw,float tilt=0,const std::array<double,3>& middle={});
// soft: seen, but nothing touches it (what is in the hand, and what is dragged).
using Box=std::array<double,6>;                                                // min x, y, z, max x, y, z in the world
struct Want { std::string id,location;Uuid uuid{};puppet::Transform at;bool soft=false;Box box{};bool moving=false,hidden=false;   // moving: it goes on moving by itself (motion.h), so nobody plans a way over it; hidden: not seen, but one stands on it all the same (decks.h)
    bool kind(const Want& o) const {return location==o.location&&uuid==o.uuid&&hidden==o.hidden;}
    bool place(const Want& o) const {return at.position==o.at.position&&at.rotation==o.at.rotation;} };
puppet::Transform straight(puppet::Transform);                                  // the same place and way, at its own size: an entity has no other, only its parts do
double scaleOf(const puppet::Transform&);                                       // how many times its size it is drawn: the length of its rows
// `inner`, given from `outer`, in the world.
puppet::Transform compose(const puppet::Transform& outer,const puppet::Transform& inner);
bool identity(const puppet::Transform&);
// A catalogue piece (scenerykinds.h) with the middle of its foot at a place (game axes), raised and tilted.
Want want(const std::string& id,const scenerykinds::Kind&,const std::array<double,3>& at,float yaw,int liftDecimetres=0,int tilt=0,bool soft=false);
enum class File:uint8_t {Loading,Ready,Failed};
struct Filled { int meshes=0,bodies=0,inWorld=0,shifted=0; };                  // inWorld: bodies the physics world took; shifted: parts put right, -1 it could not be done
struct Api {
    std::function<uint64_t(const std::string&,const Uuid&,std::string& why)> open;   // a number for the file asked for; 0: why
    std::function<File(uint64_t,std::string& why)> file;
    std::function<void(uint64_t)> close;
    std::function<uint64_t(const puppet::Transform&)> spawn;                   // the empty entity, on its way (0: not now)
    std::function<entityspawn::Poll(uint64_t token,uint64_t& entity)> poll;
    std::function<std::string(uint64_t entity,uint64_t file,float times,Filled&)> fill;   // "" when it stands, else why not; times: it will be drawn so many times as large, so it is seen from as many times as far
    std::function<bool(uint64_t entity)> alive;                                // still ours, in the world and filled
    std::function<bool(uint64_t entity,const puppet::Transform&)> move;
    std::function<void(uint64_t entity,uint64_t file,float times)> settle;     // every part exactly where it belongs, so many times as large: the game turns and shifts them by what the entity did, and what is rounded each time adds up in one that never rests
    std::function<void(uint64_t entity,bool soft)> soft;
    std::function<void(uint64_t entity)> hide;                                 // seen no more, and as solid as before
    std::function<std::vector<uint64_t>(uint64_t entity)> bodies;              // its collision bodies: what a ray meets of it
    std::function<void(const Box&)> changed;                                   // what stands here is another than before: enemies plan their way anew
    std::function<void(uint64_t token,uint64_t entity)> end;
};
constexpr double NearMetres=700,FarMetres=900;                                 // built within the first, taken away beyond the second
constexpr unsigned SpawnsPerStep=4,FilesAtOnce=8,Tries=3;constexpr size_t LooksPerStep=16;
constexpr uint64_t GroundMs=400;                                               // after the last change of a piece its ground is marked
constexpr uint64_t FileMs=30000,EntityMs=15000,KeepFileMs=8000,RetryMs=2000,SizedMs=700;   // SizedMs: so long nobody has given it another size
class Set {
public:
    explicit Set(Api a):api_(std::move(a)){}
    using Log=std::function<void(const std::string&)>;
    // world: something that changes when the game loads another one (the porter); what did not survive it is built again.
    void step(const std::vector<Want>&,const std::array<double,3>& focus,uint64_t world,uint64_t now,const Log&);
    bool idle() const {return pieces_.empty()&&files_.empty();}
    size_t standing() const;
    size_t waiting() const {return pieces_.size()-standing();}
    std::vector<uint64_t> entities() const;
    // Put there at once, between two steps (a barrel somebody aims with): false when it does not stand yet.
    bool carry(const std::string& id,const puppet::Transform& to){const auto i=pieces_.find(id);if(i==pieces_.end()||!i->second.entity||!api_.move||!api_.move(i->second.entity,to))return false;i->second.want.at=to;return true;}
    void settle(const std::string& id){const auto i=pieces_.find(id);if(i==pieces_.end()||!i->second.entity||!api_.settle)return;const auto f=files_.find(i->second.want.location);if(f!=files_.end()&&f->second.ready)api_.settle(i->second.entity,f->second.token,float(scaleOf(i->second.want.at)));}
    uint64_t entity(const std::string& id) const {const auto i=pieces_.find(id);return i==pieces_.end()?0:i->second.entity;}   // 0: it does not stand yet
    std::vector<std::string> leaving(const std::vector<Want>&) const;              // what stands and would go with this step: wanted no more, or as another piece
    std::vector<uint64_t> bodies(const std::string& id) const {const auto e=entity(id);return e&&api_.bodies?api_.bodies(e):std::vector<uint64_t>();}
    std::string why(const std::string& id) const {auto i=failed_.find(id);return i==failed_.end()?std::string():i->second.why;}
private:
    struct Piece { Want want;uint64_t file=0,token=0,entity=0,at=0,sized=0,wasToken=0,was=0;double made=1; };   // made: the size its distances are for; was: the one that stands until this one does
    struct Source { uint64_t token=0,asked=0,unused=0;bool ready=false; };
    struct Failure { Want want;unsigned tries=0;uint64_t at=0;std::string why; };
    struct Ground { std::vector<Box> boxes;uint64_t due=0; };
    void touched(const Want&,uint64_t now);
    void size(const Piece&);                                                   // its parts put where they belong, as large as it is wanted
    void back(Piece&,uint64_t now);                                            // the new one of another size is not needed: the one that stands is it again
    void drop(Piece&,const char* why,uint64_t now,const Log&);
    void fail(const Want&,const std::string& why,uint64_t now,const Log&);
    Api api_;std::map<std::string,Piece> pieces_;std::map<std::string,Source> files_;std::map<std::string,Failure> failed_;std::map<std::string,Ground> ground_;uint64_t world_=0;size_t looked_=0;
};
// Windows only; refused (thrown) when the bytes differ from the pinned build's.
Api nativeApi(discovery::Sampler&,std::function<uint64_t()> porter,std::function<void(const std::string&)> log);
}
