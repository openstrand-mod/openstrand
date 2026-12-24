#pragma once
// Which pieces of the scenery shine (scenerykinds.h), where on each its light is, how strong, and the colours a job may give one (jobs.h Object::shine). A lamp shines by
// itself, anything else does when the job says so: the light is then in the middle of it, so that a house is lit from within. Header-only and pure.
// A colour's name is part of a job's text: one that players have used stays.
#include "scenerykinds.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>
namespace mod::lampkinds {
struct Colour { const char* id;const char* title;std::array<float,3> rgb; };
inline constexpr Colour Colours[]={{"warm","Warm light",{1.f,.76f,.48f}},{"white","White light",{.92f,.96f,1.f}},{"orange","Orange light",{1.f,.45f,.1f}},{"red","Red light",{1.f,.1f,.06f}},{"green","Green light",{.2f,1.f,.35f}},{"blue","Blue light",{.18f,.42f,1.f}},{"violet","Violet light",{.68f,.25f,1.f}}};
inline constexpr const char* Off="off";                                                // it does not shine
inline const Colour* colour(const std::string& id){for(auto& c:Colours)if(id==c.id)return &c;return nullptr;}
inline constexpr float Mast=60000,Post=12000,Tube=2500,Lantern=900,Within=6000;        // how bright, in the game's own measure (lamps.h Lamp::strength)
struct Light { std::array<double,3> at{};std::array<float,3> rgb{1,1,1};float strength=0,reach=0; };   // the piece's own axes (right, forward, up), metres
inline bool lamp(const scenerykinds::Kind& k){return std::string_view(scenerykinds::familyOf(k).id)=="lamp";}
// shine: what the job says of the piece, "" nothing. A colour this version does not know is the first one.
inline std::vector<Light> lights(const scenerykinds::Kind& k,const std::string& shine){
    if(shine==Off||(shine.empty()&&!lamp(k)))return {};
    const auto* c=colour(shine);const auto rgb=(c?*c:Colours[0]).rgb;
    const double w=k.w*.1,d=k.d*.1,h=k.h*.1,x=k.x*.1,y=k.y*.1,low=-k.up*.1;
    if(!lamp(k)){const double wide=std::max({w,d,h});return {{{x,y,low+std::min(h*.5,3.)},rgb,Within,float(std::clamp(wide*1.2,6.,60.))}};}
    if(h>=15)return {{{x,y,low+h-.8},rgb,Mast,45}};                                      // floodlights on a mast
    if(h>=4){                                                                             // a street lamp: over the road, not over its own foot
        const double arm=d/2-.4,top=low+h-.35;
        if(d<1)return {{{x,y,top},rgb,Post,20}};
        if(std::abs(y)<.3)return {{{x,y-arm,top},rgb,Post,20},{{x,y+arm,top},rgb,Post,20}};
        return {{{x,y+(y>0?arm:-arm),top},rgb,Post,20}};}
    if(std::max(w,h)>=1)return {{{x,y,low+h*.6},rgb,Tube,10}};
    return {{{x,y,low+h*.6},rgb,Lantern,7}};}
}
