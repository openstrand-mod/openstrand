#pragma once
// The game's own scenery a job may place (jobs.h Object, asset "scenery:PIECE"): the prefabs its world is built from, by the
// name of their file, on cards of the catalogue ("Ruined building" has more than 80 looks). They stand for as long as the job is
// loaded, in every member's own game, and are never saved (scenery.h). The table is names, UUIDs and sizes only. Left out:
// what has no picture, what is smaller than a hand and what is larger than the world loaded around a player.
// The last cards are no scenery of its world but single meshes out of its other files: the figures that stand about in Sam's room, helmets, a
// helicopter, holograms. Nothing touches them, so a job may have them at any size (`size`, percent): a crystal as large as a house, a toy.
// Header-only and pure.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
namespace mod::scenerykinds {
struct Folder { const char* path;const char* inner; };
// Sizes in decimetres. x, y: the middle of it from the file's own origin; up: raised by this it stands on the ground.
// file: for a single mesh its whole Location after "ds/models/"; scale: the sizes here are at so many times what is in the file.
struct Kind { const char* name;uint16_t folder;const char* uuid;uint16_t w,d,h;int16_t x,y,up;uint16_t bodies;const char* file=nullptr;float scale=1;
    bool solid() const {return bodies>0;}
    float radius() const {return std::max(1.f,float(std::max(w,d))*.05f);} };          // about its size on the ground, in metres
struct Family { const char* id;const char* title;const char* shelf;uint16_t first,count,shown; };
#include "scenerykinds_data.h"
inline constexpr const char* Prefix="scenery:";
inline constexpr int LiftMin=-500,LiftMax=2000,TiltMax=90;                              // decimetres; degrees, its front up
inline constexpr unsigned SizeMin=5,SizeMax=3000,SizeOwn=100,Largest=1000;              // percent of what it is by itself, for a piece without bodies; and no way more than this, in decimetres
inline unsigned sizeMost(const Kind& k){return std::clamp(Largest*100u/std::max(1u,unsigned(std::max({k.w,k.d,k.h}))),SizeOwn,SizeMax);}
// The piece at a size: everything measured on it grows with it.
inline Kind grown(Kind k,unsigned size){
    if(size==SizeOwn)return k;
    const double q=size/100.;const auto u=[&](uint16_t v){return uint16_t(std::clamp(std::lround(v*q),1L,65535L));};const auto s=[&](int16_t v){return int16_t(std::clamp(std::lround(v*q),-32767L,32767L));};
    k.w=u(k.w);k.d=u(k.d);k.h=u(k.h);k.x=s(k.x);k.y=s(k.y);k.up=s(k.up);k.scale=float(k.scale*q);return k;}
inline bool is(const std::string& asset){return asset.rfind(Prefix,0)==0;}
inline const Kind* named(std::string_view name){
    static const std::unordered_map<std::string_view,const Kind*> all=[]{std::unordered_map<std::string_view,const Kind*> m;for(auto& k:Kinds)m[k.name]=&k;return m;}();
    const auto i=all.find(name);return i==all.end()?nullptr:i->second;}
// By its asset name in a job, "scenery:ruin_buld_p005".
inline const Kind* find(const std::string& asset){return is(asset)?named(std::string_view(asset).substr(std::string_view(Prefix).size())):nullptr;}
inline std::string asset(const Kind& k){return std::string(Prefix)+k.name;}
// Which line of the table a piece is. What stands in a job is a copy of its line, at its own size (grown): the name says which one, not where the copy lies
// (live 2026-12-26: no lamp of a job was taken for a lamp, and all of them stayed dark).
inline size_t lineOf(const Kind& k){
#ifdef MUTANT_SCENERY_COPY_LOST
    return size_t(&k-Kinds);
#else
    const Kind* own=named(k.name);return own?size_t(own-Kinds):0;
#endif
}
inline const Family& familyOf(const Kind& k){const size_t at=lineOf(k);for(auto& f:Families)if(at>=f.first&&at<size_t(f.first)+f.count)return f;return Families[0];}
inline const Family* family(const std::string& id){for(auto& f:Families)if(id==f.id)return &f;return nullptr;}
inline size_t lookOf(const Kind& k){return lineOf(k)-familyOf(k).first;}             // which of its card's, from 0
// The file's Location, as the game names it.
inline std::string location(const Kind& k){
    if(k.file)return std::string("ds/models/")+k.file;
    const std::string name=k.name;std::string base=name;const auto c=name.rfind("_c");const auto& f=Folders[k.folder];
    if(c!=std::string::npos&&c+2<name.size()&&name.find_first_not_of("0123456789",c+2)==std::string::npos&&std::string_view(f.path).rfind("compound_blocks",0)!=0)base=name.substr(0,c);
    return "ds/models/"+std::string(f.path)+"/"+base+"/"+f.inner+"/"+name;}
// "23 x 26 m, 15 m high"
inline std::string size(const Kind& k){
    auto m=[](unsigned dm){return dm>=100?std::to_string((dm+5)/10):std::to_string(dm/10)+(dm%10?"."+std::to_string(dm%10):"");};
    return m(k.w)+" x "+m(k.d)+" m, "+m(k.h)+" m high";}
}
