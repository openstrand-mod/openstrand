#pragma once
// How what lies about to be picked up looks (picks.h): the sign and the colour of each kind, and the game's own mesh that turns there where the game can draw it: its chiral crystals,
// Sam's boots, a helmet from the trenches, a toy porter, a lock box. Names, UUIDs and sizes only. Header-only and pure.
#include "icons.h"
#include "overlay.h"
#include "pickkinds.h"
#include "rig.h"
#include <cmath>
#include <string>
namespace mod::pickart {
using pickkinds::Id;
inline uint16_t sign(Id id){switch(id){case Id::Leap:return icons::Launch;case Id::Speed:return icons::Speed;case Id::Shield:return icons::Shield;case Id::Blood:return icons::Drop;case Id::Giant:return icons::Person;case Id::Surprise:return icons::Star;default:return icons::Crystal;}}
inline uint32_t color(Id id,unsigned tint){return id==Id::Crystal?pickkinds::Tints[tint<pickkinds::TintCount?tint:0].color:pickkinds::of(id).color;}
// What light it gives of itself: red, green and blue of its colour, 0 to 1.
inline std::array<float,3> light(uint32_t c){auto part=[&](int s){const float v=float(c>>s&255)/255;return v*v;};return {part(0),part(8),part(16)};}
// A mesh of the game's: the middle of its foot from its own origin, how far that is under it, and its height (decimetres, as scenerykinds.h); drawn `scale` times as large, `lean` degrees.
struct Mesh { const char* location;const char* uuid;double x,y,up,height;float scale;float lean; };
inline const Mesh* mesh(Id id,unsigned worth=pickkinds::WorthDefault){
    static constexpr Mesh Small{"ds/models/characters/cst_crystal/core/cst_main_middle_sta/model/model","23b47f717d9d36a2b17a0b12e1783a02",.12,.15,3.44,8.8,.72f,0},Big{"ds/models/characters/cst_crystal/core/cst_main_big_sta/model/model","47285625cd22319a8d8ab11575e61714",-.19,.97,3.47,10.84,.95f,0},
        Boot{"ds/models/characters/sam_sam/core/sam_boot_mk3_r_sta/model/model","01bd816e76f0384c966eeeade52baca3",-.04,.01,.16,1.69,4.2f,18},Quick{"ds/models/characters/sam_sam/core/sam_boot_mk2_r_sta/model/model","12d85199c0ea3e3f865e45c4f2deabe1",.04,.06,.11,1.59,4.4f,-12},
        Helmet{"ds/models/item/wwoh_wwohelmet/core/wwoh_main_def/model/model","5aed6cde68953ffb8f25d676d05e88af",0,.16,-.48,1.28,5.f,14},Toy{"ds/models/characters/sam_sam/core/sam_grfg_suitcdt_low/model/model","11dd65bddd253bf2acf145e360ff05b1",0,-.02,0,.56,12.f,0};
    switch(id){case Id::Crystal:return worth>=20?&Big:&Small;case Id::Leap:return &Boot;case Id::Speed:return &Quick;case Id::Shield:return &Helmet;case Id::Giant:return &Toy;default:return nullptr;}}   // blood and a surprise are their sign alone
// Up and down a little, each in its own time: the picture and the game's mesh go by the same clock (overlay.h clock).
inline double floats(double seconds,double x,double y){return .07*std::sin(seconds*1.9+x*.7+y*.9);}
// Where the mesh goes, turning about its middle there.
inline puppet::Transform placed(const Mesh& m,const std::array<double,3>& at,double seconds){
    const double a=seconds*.75+at[0]*.6+at[1]*.35,c=std::cos(a),s=std::sin(a),t=double(m.lean)*3.14159265358979/180,u=std::cos(t),v=std::sin(t);const double r[9]={c,-s,0,s*u,c*u,v,-s*v,-c*v,u};
    puppet::Transform mid;mid.position={at[0],at[1],at[2]+floats(seconds,at[0],at[1])};for(size_t i=0;i<9;++i)mid.rotation[i]=float(r[i]);
    return rig::origin(mid,m.x,m.y,-m.up,m.height,m.scale);}
inline overlay::Gem gem(Id id,unsigned tint,const overlay::Vec3& at,bool drawn){overlay::Gem g;g.at=at;g.color=color(id,tint);g.icon=sign(id);g.crystal=id==Id::Crystal;g.drawn=drawn;g.radius=g.crystal?.42f:.62f;return g;}
}
