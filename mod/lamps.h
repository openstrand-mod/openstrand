#pragma once
// Lamps that shine, where the mod wants them, in this game only (docs/design/world-light.md): the game's own light nodes, made by their own resource and put into the
// picture as a mesh of the scenery is (game_offsets.md "Lights at will"). Nothing of the game's files is needed for one, and nothing of it is changed.
// Set is pure (what is wanted against what shines); the game's side is Api.
#include "codepins.h"
#include "discovery.h"
#include "puppet.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace mod::lamps {
struct Lamp { std::array<double,3> at{};std::array<float,3> colour{1,1,1};float strength=0,reach=0; };   // game axes, z up; how bright it is, in the game's own measure; metres
bool operator==(const Lamp&,const Lamp&);
bool sound(const Lamp&);                                         // numbers the game can take
// A resource of our own makes it; the numbers of an OmniLightResource (reflected members).
constexpr uint64_t Resource=0x49fc210,ResourceSize=0x180,ResColour=0x40,ResStrength=0x50,ResFade=0x160,ResReach=0x164,ResShadows=0x7b,ResUnit=0xf0;
constexpr uint64_t Allocate=0x19f12f0,Build=0x1c9fc50,Make=0x1c91750,SetPlace=0x1e0b020,Release=0x19f5e50;   // Make(resource, scene, 1): as the game makes the lamps on its things (0x355afb0)
constexpr uint64_t Scene=0x578c120,Leave=0x1a95430,InPicture=0x88;                    // Leave(scene, node, 1); bit 26 of the node's flags: it is in the picture
constexpr uint64_t World=0x578c130,WorldVtable=0x3c0e780,AddSlot=0x28,TakeSlot=0x30,Drawable=0x60;
const codepins::Table& pins();
struct Api {
    std::function<uint64_t()> world;                             // something that changes when the game loads another one, 0 there is none
    std::function<uint64_t(const Lamp&)> light;                  // it shines from now on; 0: it could not be made
    std::function<void(uint64_t)> out;                           // and no more
    std::function<bool(uint64_t,const Lamp&)> move;              // the same light in another place; false: it has to be made anew
};
Api nativeApi(const discovery::Sampler&);                        // throws with why not
constexpr size_t Most=128,PerStep=8;
// As many as there may be, the nearest to him.
std::map<std::string,Lamp> nearest(const std::map<std::string,Lamp>&,const std::array<double,3>& eye,size_t most=Most);
class Set {
public:
    explicit Set(Api a):api_(std::move(a)){}
    void step(const std::map<std::string,Lamp>& wanted);         // a few in every tick. One that changed is made anew, one that only stands elsewhere is moved
    size_t shining() const {return lit_.size();}
private:
    struct Lit { uint64_t node=0;Lamp lamp; };
    Api api_;std::map<std::string,Lit> lit_;std::map<std::string,Lamp> refused_;uint64_t world_=0;
};
}
