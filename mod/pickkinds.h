#pragma once
// What a job may leave about to be picked up (docs/design/picks.md): crystals to collect, and things that make whoever goes through them quicker, larger or unhurt for a
// while. By the asset name in a job ("pick:crystal"); what becomes of them is picks.h. Header-only and pure. A name that jobs have used stays.
#include <cstddef>
#include <cstdint>
#include <string>
namespace mod::pickkinds {
enum class Id : uint8_t { Crystal, Leap, Speed, Shield, Blood, Giant, Surprise };
constexpr unsigned Ids=7;
// seconds: how long he has what it gives, 0 it is done at once; back: it is there again after so many, 0 never. color: 0xAABBGGRR.
struct Kind { Id id;const char* name;const char* title;const char* what;const char* gives;unsigned seconds,back;uint32_t color; };
inline constexpr Kind Kinds[]={
    {Id::Crystal,"pick:crystal","Crystal","To collect: all of them, or the most in a match. Those of one colour belong together, and once they are collected something can follow.","Crystal",0,0,0xff4fc8ff},
    {Id::Leap,"pick:leap","Big leaps","For 15 seconds the jump key carries whoever took it 60 metres far, and once more in the air.","Big leaps",15,20,0xffe8d24a},
    {Id::Speed,"pick:speed","Fast feet","For 10 seconds twice as fast on foot. A vehicle has jets for as long.","Fast feet",10,20,0xff4da6ff},
    {Id::Shield,"pick:shield","Shield","For 10 seconds nothing hurts whoever took it.","Shield",10,30,0xffffb35a},
    {Id::Blood,"pick:blood","Blood","All the blood and stamina there is, at once.","Blood",0,30,0xff5a4dff},
    {Id::Giant,"pick:giant","Giant","For 12 seconds three times as large. In a race or a match whoever gets under those feet is thrown.","Giant",12,45,0xff63d98a},
    {Id::Surprise,"pick:surprise","Surprise","One of the others, another each time.","Surprise",0,20,0xffff8ad0}};
inline constexpr const char* Prefix="pick:";
inline bool is(const std::string& asset){return asset.rfind(Prefix,0)==0;}
inline const Kind* find(const std::string& asset){for(auto& k:Kinds)if(asset==k.name)return &k;return nullptr;}
inline const Kind& of(Id id){return Kinds[size_t(id)<Ids?size_t(id):0];}
// The colours of crystals: those of one colour are one set, for a goal and for what follows.
struct Tint { const char* id;const char* title;uint32_t color; };
inline constexpr Tint Tints[]={{"gold","Gold",0xff4fc8ff},{"blue","Blue",0xffffb04a},{"green","Green",0xff72e08a},{"red","Red",0xff5560ff},{"violet","Violet",0xffff7ec4},{"white","White",0xfffff4ea}};
constexpr unsigned TintCount=6;
inline int tint(const std::string& id){for(unsigned i=0;i<TintCount;++i)if(id==Tints[i].id)return int(i);return -1;}   // -1: no such colour
inline constexpr const char* Any="any";                       // of every colour, in a goal or a condition
constexpr int LiftMax=2000,LiftDefault=11;                    // decimetres over its place: about where his hands are
constexpr unsigned WorthMin=1,WorthMax=100,WorthDefault=5;    // points a crystal is worth in a match
constexpr unsigned BackMin=5,BackMax=600,Most=300;            // seconds; in one job
constexpr double LeapMetres=60,SpeedTimes=2,GiantTimes=3;constexpr unsigned LeapAgain=1;
}
