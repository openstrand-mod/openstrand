#include "ridecam.h"
#include "image.h"
#include "codepatch.h"
#include "codepins.h"
#include "gamelayout.h"
#include <cmath>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::ridecam {
uint16_t parameter(uint8_t kind,bool road){
    // The game's ride action table (state 2): normal, then on a road.
    switch(kind){
#ifndef MUTANT_RIDECAM_KINDS
        case 1: return road?ParamBikeRoad:ParamBike;      // the trike: the game's "bike"
        case 2: return road?ParamTruckRoad:ParamTruck;
        case 3: return road?ParamCarRoad:ParamCar;        // the roadster: the game's "car"
#else
        case 1: return road?ParamCarRoad:ParamCar;
        case 2: return road?ParamTruckRoad:ParamTruck;
        case 3: return road?ParamBikeRoad:ParamBike;
#endif
        default: return 0;
    }
}
bool yawQuaternion(const std::array<float,9>& r,float (&q)[4]){
    const double fx=r[3],fy=r[4],fz=r[5];
    const double h=std::sqrt(fx*fx+fy*fy);
    if(!(h>1e-3))return false;
    const double yaw=std::atan2(-fx,fy),pitch=std::atan2(fz,h);   // about up, 0 = along +y; about the right axis, nose up > 0
    const double cy=std::cos(yaw/2),sy=std::sin(yaw/2),cp=std::cos(pitch/2),sp=std::sin(pitch/2);
    // Rz(yaw) * Rx(pitch): the value the game's own ride action stores (measured by the partner against it)
    q[0]=float(cy*sp);q[1]=float(sy*sp);q[2]=float(sy*cp);q[3]=float(cy*cp);
    return true;
}
std::array<float,3> sanePoint(const std::array<float,3>& p){
    for(float v:p)
#ifndef MUTANT_RIDECAM_SANE
        if(!std::isfinite(v)||std::fabs(v)>MaxPointM)return {0,0,0};
#else
        if(!std::isfinite(v))return {0,0,0};
#endif
    return p;
}
std::array<double,3> leadOf(const std::array<double,3>& now,const std::array<double,3>& before,bool have,uint64_t nowMs,uint64_t beforeMs){
    std::array<double,3> d{};
#ifndef MUTANT_RIDECAM_LEAD
    if(!have||nowMs<=beforeMs||nowMs-beforeMs>LeadWindowMs)return d;
#else
    if(!have)return d;
#endif
    for(size_t k=0;k<3;++k)d[k]=now[k]-before[k];
    const double len=std::sqrt(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
    if(len>MaxLeadM)return {0,0,0};
    return d;
}
std::optional<Feed> makeFeed(uint8_t kind,bool road,const puppet::Transform& at,const std::array<float,3>& cp,const std::array<double,3>& lead){
    Feed f;f.parameter=parameter(kind,road);
    if(!f.parameter)return std::nullopt;
    const auto p=sanePoint(cp);const auto& r=at.rotation;
    // The camera point is in the vehicle's frame (right, forward, up rows): world = origin + p.x*right + p.y*forward + p.z*up.
    for(size_t k=0;k<3;++k)
        f.base[k]=float(at.position[k]+double(p[0])*r[k]+double(p[1])*r[3+k]+double(p[2])*r[6+k]+lead[k]);
    f.haveYaw=yawQuaternion(at.rotation,f.yaw);
    return f;
}
bool ignoreTreeFor(const Published& p,uint64_t player,bool fromCamera,uint64_t now){
    if(!p.enabled.load()||!fromCamera||!player||player!=p.porter.load())return false;
    const uint64_t v=p.vehicle.load(),at=p.fedAt.load();
#ifndef MUTANT_RIDECAM_FRESH
    return v&&at&&now>=at&&now-at<=FeedFreshMs;
#else
    return v!=0;
#endif
}
bool ignoreParentFor(const Published& p,uint64_t mode,uint64_t now){
    if(!p.enabled.load()||!mode||mode!=p.mode.load())return false;
    const uint64_t v=p.vehicle.load(),at=p.fedAt.load();
    return v&&at&&now>=at&&now-at<=FeedFreshMs;
}
bool Feeder::feed(uint64_t porter,uint64_t vehicle,uint8_t kind,const puppet::Transform& at,Api& api,Published& pub,uint64_t now,std::string& why){
    if(!api.mode||!api.write||!api.still){why="no camera API";return false;}
    if(porter!=porter_||vehicle!=vehicle_){porter_=porter;vehicle_=vehicle;mode_=0;haveBefore_=false;failed_=false;}
    if(failed_){why="the camera write failed on this ride";return false;}
    if(mode_&&!api.still(mode_,porter)){mode_=0;++n_.modeLost;}
    if(!mode_){
        mode_=api.mode(porter);
        if(!mode_){why="the porter's camera mode is not found";return false;}
    }
    // The camera's collision: this vehicle ignored for this porter (also when the kind has no ride camera).
    pub.set(mode_,porter,vehicle,now);
    const bool road=api.onRoad&&api.onRoad(vehicle);
    const auto cp=api.cameraPoint?api.cameraPoint(vehicle):std::array<float,3>{0,0,0};
    const auto lead=leadOf(at.position,before_,haveBefore_,now,beforeMs_);
    before_=at.position;beforeMs_=now;haveBefore_=true;
    auto feed=makeFeed(kind,road,at,cp,lead);
    if(!feed){why="no ride camera for this kind of vehicle";return false;}
    if(!api.write(mode_,*feed)){++n_.writeFailures;failed_=true;pub.clear();why="writing the camera request failed: off for this ride";return false;}
    active_=true;parameter_=feed->parameter;++n_.feeds;
    return true;
}
void Feeder::stop(Published& pub){
#ifndef MUTANT_RIDECAM_STOP
    pub.clear();
#endif
    if(active_)++n_.stops;
    active_=false;parameter_=0;mode_=0;vehicle_=0;porter_=0;haveBefore_=false;failed_=false;
}


// ---- The code the feature rests on (game-free: the tests run it on fake images of both builds) ----------------------------
namespace {
const codepins::Table allSites={
        {"camera update: the active module's select (vt+0x30), the parameter in use (+0x578)",0x26bef67,{0x48,0x8b,0x8b,0x68,0x05,0x00,0x00,0x48,0x8b,0x01,0xff,0x50,0x30,0x0f,0xb7,0x8b,0x78,0x05,0x00,0x00}},
        {"camera update: the requests reset (+0x588, 0x17B)",0x26beff4,{0xc7,0x83,0x88,0x05,0x00,0x00,0x7b,0x01,0x7b,0x01}},
        {"camera update: the Around request reset (+0x598)",0x26bf020,{0xc7,0x83,0x98,0x05,0x00,0x00,0x7b,0x01,0x7b,0x01}},
        {"Around select: the request (+0x598) and its flags (+0x5BC)",0x26dc07c,{0x4c,0x8b,0x46,0x08,0x66,0x45,0x39,0xa0,0x98,0x05,0x00,0x00,0x74,0x7f,0x41,0x8b,0x90,0xbc,0x05,0x00,0x00},{{"xbox",{0x4c,0x8b,0x4f,0x08,0x66,0x45,0x39,0xa9,0x98,0x05,0x00,0x00,0x74,0x7f,0x45,0x8b,0x81,0xbc,0x05,0x00,0x00}}}},
        {"camera base: the parameter's BaseType (+0x2C)",0x26ce127,{0x0f,0xb6,0x5a,0x2c},{{"xbox",{0x0f,0xb6,0x72,0x2c}}}},
        {"camera base: Manual = +0x630",0x26ce300,{0xc5,0xf8,0x10,0x87,0x30,0x06,0x00,0x00}},
        {"camera attach: controller +0x54D0 = the mode + 0x20",0x269535a,{0x4c,0x89,0xa3,0xd0,0x54,0x00,0x00},{{"xbox",{0x4c,0x89,0xb3,0xd0,0x54,0x00,0x00}}}},
        {"camera attach: +0x278 the player, +0x280 the controller",0x26952fa,{0x4c,0x89,0xbe,0x78,0x02,0x00,0x00,0xe8,-1,-1,-1,-1,0x48,0x89,0x86,0x80,0x02,0x00,0x00},{{"xbox",{0x4c,0x89,0xa7,0x78,0x02,0x00,0x00,0xe8,-1,-1,-1,-1,0x48,0x89,0x87,0x80,0x02,0x00,0x00}}}},
        {"ride action: controller +0x54D0",0x2775a0c,{0x4c,0x8b,0xa8,0xd0,0x54,0x00,0x00},{{"xbox",{0x4c,0x8b,0xb8,0xd0,0x54,0x00,0x00}}}},
        {"ride action: the truck's parameter 0x2B",0x2775b2b,{0xbb,0x2b,0x00,0x00,0x00}},
        {"ride action: the Manual base (+0x630)",0x2775c0a,{0x49,0x8d,0x85,0x10,0x06,0x00,0x00,0x48,0x0f,0x44,0xc1},{{"xbox",{0x49,0x8d,0x87,0x10,0x06,0x00,0x00,0x48,0x0f,0x44,0xc1}}}},
        {"ride action: the request (+0x598)",0x2775c2c,{0x49,0x8d,0x85,0x78,0x05,0x00,0x00,0x48,0x0f,0x44,0xc1,0xb9,0xbc,0x05,0x00,0x00},{{"xbox",{0x49,0x8d,0x87,0x78,0x05,0x00,0x00,0x48,0x0f,0x44,0xc1,0xb9,0xbc,0x05,0x00,0x00}}}},
        {"ride action: the flags (+0x5BC)",0x2775c4e,{0x49,0x8d,0x85,0x9c,0x05,0x00,0x00,0x48,0x0f,0x44,0xc1},{{"xbox",{0x49,0x8d,0x87,0x9c,0x05,0x00,0x00,0x48,0x0f,0x44,0xc1}}}},
        {"ride action: in a vehicle (+0x147B)",0x2775c6e,{0x49,0x8d,0x85,0x5b,0x14,0x00,0x00,0x48,0x0f,0x44,0xc1},{{"xbox",{0x49,0x8d,0x87,0x5b,0x14,0x00,0x00,0x48,0x0f,0x44,0xc1}}}},
        {"camera look: the heading (+0xC14) plus the input",0x26d89b6,{0xc5,0xb2,0x58,0x86,0x14,0x0c,0x00,0x00},{{"xbox",{0xc5,0xaa,0x58,0x83,0x14,0x0c,0x00,0x00}}}},
        {"camera look: the heading stored",0x26d8a06,{0xc5,0xfa,0x11,0x86,0x14,0x0c,0x00,0x00},{{"xbox",{0xc5,0xfa,0x11,0x83,0x14,0x0c,0x00,0x00}}}},
        {"ride action: the base point of the vehicle (0x14283E090)",0x2775bbb,{0x48,0x8d,0x55,0xa0,0x48,0x8d,0x4c,0x24,0x70,0xe8},{{"xbox",{0x48,0x8d,0x55,0x90,0x48,0x8d,0x4c,0x24,0x70,0xe8}}}},
        {"the base point: +0xA60 in the transform +0xC8",0x283e0d4,{0xb9,0x60,0x0a,0x00,0x00,0x48,0x85,0xc0,0xba,0xc8,0x00,0x00,0x00,0x4c,0x8d,0x80,0x40,0x0a,0x00,0x00,0x4c,0x0f,0x44,0xc1,0x48,0x8d,0x88,0xa8,0x00,0x00,0x00}},
        {"ride action: the yaw quaternion (+0x730) and its flags (+0x147F |= 0x60)",0x2775d2a,{0x49,0x8d,0x85,0x10,0x07,0x00,0x00,0xb9,0x30,0x07,0x00,0x00,0x4d,0x85,0xed,0xc5,0xf8,0x10,0x45,0x00,0x48,0x0f,0x44,0xc1,0xba,0x7f,0x14,0x00,0x00,0xc5,0xfa,0x7f,0x00,0x49,0x8d,0x85,0x5f,0x14,0x00,0x00,0x48,0x0f,0x44,0xc2,0x80,0x08,0x60},{{"xbox",{0x49,0x8d,0x87,0x10,0x07,0x00,0x00,0xb9,0x30,0x07,0x00,0x00,0xba,0x7f,0x14,0x00,0x00,0x48,0x0f,0x44,0xc1,0xc5,0xf8,0x11,0x00,0x49,0x8d,0x87,0x5f,0x14,0x00,0x00,0x48,0x0f,0x44,0xc2,0xba,0x78,0x05,0x00,0x00,0x80,0x08,0x60}}}},
        {"the camera filter's player ignore (the mounted-on entity tree)",0x382fd30,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x44,0x89,0x41,0x08,0x48,0x8b,0xda,0x48,0x8b,0xf9,0x48,0x85,0xd2,0x74,0x30,0x48,0x8d,0x8a,0x90,0x00,0x00,0x00,0x48,0x8d,0x15,-1,-1,-1,-1,0xe8,-1,-1,-1,-1,0x48,0x85,0xc0,0x74,0x0d,0x48,0x8b,0x40,0x50,0x48,0x85,0xc0,0x74,0x04,0x48,0x8b,0x58,0x48,0x48,0x8b,0xd7,0x48,0x8b,0xcb,0xe8},{{"xbox",{}}}},
        {"the entity tree ignore",0x2380b80,{0x4c,0x8b,0xc2,0x45,0x33,0xc9,0x48,0x8b,0xd1,0x48,0x8b,0x0d,-1,-1,-1,-1,0x48,0x8b,0x89,0x18,0x04,0x00,0x00,0xe9}},
        {"the camera collision cast's filter setup (the player +0x278)",0x26c8fb7,{0x48,0x8b,0x97,0x78,0x02,0x00,0x00,0x48,0x8b,0xce,0xe8},{{"xbox",{0x48,0x8b,0x9e,0x78,0x02,0x00,0x00,0xc7,0x86,0x80,0x15,0x00,0x00,0x36,0x00,0x00,0x00}}}},
        {"the filter's ignore-list append (+0x18)",0x1c390e0,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x18,0x48,0x8b,0xfa,0x8b,0x13,0x3b,0x51,0x1c,0x75,0x0b,0x83,0xc2,0x10,0x48,0x8b,0xcb,0xe8},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x18,0x48,0x8b,0xf2,0x8b,0x13,0x3b,0x51,0x1c,0x75,0x10,0x83,0xc2}}}},
        {"the filter's ignore list sort (the pinned build: the filter; the Xbox build: begin, end)",0x1c47730,{0x48,0x83,0xec,0x58,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x48,0x48,0x8b,0x41,0x20,0x48,0x63,0x51,0x18},
         {{"xbox",{0x48,0x3b,0xca,0x0f,0x83,-1,-1,-1,-1,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x48}}}},
        {"the camera filter build (the player +0x278, his parent +0x70)",0x2698a50,{0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x28,0x48,0x8b,0x81,0x78,0x02,0x00,0x00,0x48,0x8b,0xea,0x4c,0x89,0x64,0x24,0x60,0x4c,0x89,0x7c,0x24,0x20,0x4c,0x8b,0xf9,0x48,0x8b,0x78,0x70,0x48,0x85,0xff,0x74,0x77},{{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x81,0x78,0x02,0x00,0x00,0x45,0x33,0xff,0x4c,0x8b,0xf2,0x48,0x8b,0xe9,0x48,0x8b,0x78,0x70,0x48,0x85,0xff,0x0f,0x84}}}},
        {"the camera filter build: the parent's ignore",0x2698add,{0x49,0x8b,0x8f,0x78,0x02,0x00,0x00,0x48,0x8b,0xd5,0x48,0x8b,0x49,0x70,0xe8},{{"xbox",{0x48,0x8b,0x85,0x78,0x02,0x00,0x00,0x48,0x8b,0x48,0x70,0x48,0x85,0xc9,0x48,0x8d,0x51,0x38,0x49,0x8b,0xce,0x49,0x0f,0x44,0xd7,0xe8,-1,-1,-1,-1,0x49,0x63,0x4e,0x18,0x49,0x8b,0x46,0x20,0x48,0x8d,0x14,0xc8,0x48,0x8b,0xc8,0xe8,-1,-1,-1,-1}}}},
        {"the entity ignore (+0x38, the filter's finish)",0x2380b00,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xda,0x33,0xc0,0x48,0x85,0xc9,0x48,0x8d,0x51,0x38,0x48,0x8b,0xcb,0x48,0x0f,0x44,0xd0,0xe8,-1,-1,-1,-1,0x48,0x8b,0xcb,0x48,0x83,0xc4,0x20,0x5b,0xe9},{{"xbox",{}}}},
};
// The Xbox build's own sites: the four inline FilterIgnorePlayer calls (the camera's attach and the collision cast's three filter
// setups). Each is `mov rcx,[world]; lea r8,[mode+CastFilters]; xor r9d,r9d; mov rdx,<entity>; mov rcx,[rcx+0x418]; call IgnoreWorld`.
// The registers differ per site (rdi/rsi, r12/rbx); the entity is the player's resolved tree root, and the filter the mode's.
}
const image::BuildOnly XboxAttachLoad={"xbox",0x27148d6},XboxCastLoad1={"xbox",0x271f8ad},XboxCastLoad2={"xbox",0x271fd43},XboxCastLoad3={"xbox",0x271fde8};
const std::vector<codepins::OnlyPin> xboxCastSites={
    {"camera attach: the player's tree ignored by the cast filter (+0x1578)",XboxAttachLoad,{0x48,0x8b,0x0d,-1,-1,-1,-1,0x4c,0x8d,0x87,0x78,0x15,0x00,0x00,0x45,0x33,0xc9,0x49,0x8b,0xd4,0x48,0x8b,0x89,0x18,0x04,0x00,0x00,0xe8,-1,-1,-1,-1}},
    {"camera cast: the player's tree ignored by the first filter (+0x1578)",XboxCastLoad1,{0x48,0x8b,0x0d,-1,-1,-1,-1,0x4c,0x8d,0x86,0x78,0x15,0x00,0x00,0x45,0x33,0xc9,0x48,0x8b,0xd3,0x48,0x8b,0x89,0x18,0x04,0x00,0x00,0xe8,-1,-1,-1,-1}},
    {"camera cast: the player's tree ignored by the second filter (+0x16C8)",XboxCastLoad2,{0x48,0x8b,0x0d,-1,-1,-1,-1,0x4c,0x8d,0x86,0xc8,0x16,0x00,0x00,0x45,0x33,0xc9,0x48,0x8b,0xd3,0x48,0x8b,0x89,0x18,0x04,0x00,0x00,0xe8,-1,-1,-1,-1}},
    {"camera cast: the player's tree ignored by the third filter (+0x1730)",XboxCastLoad3,{0x48,0x8b,0x0d,-1,-1,-1,-1,0x4c,0x8d,0x86,0x30,0x17,0x00,0x00,0x45,0x33,0xc9,0x48,0x8b,0xd3,0x48,0x8b,0x89,0x18,0x04,0x00,0x00,0xe8,-1,-1,-1,-1}}};
namespace {
// The camera filter build's inline parent ignore on the Xbox build: its two calls (the append at +0x19, the sort at +0x2d from the
// start of the pin 0x2698add's place), and the call of an inline site: the direct call at `call` reaches the pinned-build RVA `want`.
const image::BuildOnly XboxParentAppend={"xbox",0x2717b0a},XboxParentSort={"xbox",0x2717b1e};
const image::BuildOnly XboxCastCalls[]={{"xbox",0x27148f1},{"xbox",0x271f8c8},{"xbox",0x271fd5e},{"xbox",0x271fe03}};
std::string callReaches(const discovery::Sampler& s,const char* what,const image::BuildOnly& call,uint64_t want){
    const uint64_t at=s.base.only(call);
    if(image::unmapped(at))return std::string(what)+" has no place in this game build";
    uint8_t op=0;int32_t rel=0;
    if(!codepins::read(s,at,&op,1)||op!=0xe8||!codepins::read(s,at+1,&rel,4))return std::string(what)+" is not the direct call the camera makes";
    if(image::unmapped(s.base+want)||at+5+uint64_t(int64_t(rel))!=s.base+want)return std::string(what)+" does not reach "+codepins::hexRva(want)+" as in the pinned build";
    return {};
}
}
const codepins::Table& sites(const std::string& build){
#ifndef MUTANT_RIDECAM_XBOX_TABLE
    if(build!="xbox")return allSites;
#else
    return allSites;
#endif
    // This build has no FilterIgnorePlayer call in the camera and no entity-ignore function: the pins that name "absent" are left out.
    static const codepins::Table x=[]{codepins::Table t;
        for(const auto& p:allSites){bool gone=false;for(const auto& b:p.builds)gone|=std::string(b.build)=="xbox"&&b.bytes.empty();if(!gone)t.push_back(p);}
        return t;}();
    return x;
}
uint64_t castModeOf(const Published& p,uint64_t filter){
    const uint64_t mode=p.mode.load();
    if(!mode)return 0;
    for(uint64_t off:CastFilters)
#ifndef MUTANT_RIDECAM_CAST
        if(filter==mode+off)return mode;
#else
        if(filter>=off)return mode;   // the mutant: any filter is the mode's
#endif
    return 0;
}
bool ignoreParentTree(const ParentOps& o,uint64_t vehicle,uint64_t filter){
    if(!vehicle||!filter)return false;
    if(!o.xbox){if(!o.whole)return false;o.whole(vehicle,filter);return true;}
    if(!o.append||!o.sort||!o.read)return false;
    int32_t n=0;uint64_t items=0;
#ifdef MUTANT_RIDECAM_PARENT_ORDER
    if(!o.read(filter+FilterCount,&n,4)||!o.read(filter+FilterItems,&items,8))return false;   // the mutant: the list read before the append
#endif
    o.append(filter,vehicle+EntityTree);
#ifndef MUTANT_RIDECAM_PARENT_ORDER
    if(!o.read(filter+FilterCount,&n,4)||!o.read(filter+FilterItems,&items,8))return false;
#endif
    if(!items||n<=0)return false;
#ifndef MUTANT_RIDECAM_PARENT_SORT
    o.sort(items,items+8ull*uint32_t(n));
#endif
    return true;
}
std::string verify(const discovery::Sampler& s){
    static codepins::Once pinned,xbox;
    const std::string build=codepins::buildName(s);
    const bool x=build=="xbox";
    if(auto why=(x?xbox:pinned).verify(s,sites(build));!why.empty())return "ride camera sites: "+why;
    // The vtables the feed reads (through the map on a mapped build): the mode, its weak base and the Around module's select slot.
    struct Slot{uint64_t vt;unsigned slot;uint64_t fn;};
    for(const Slot& k:{Slot{ModeVtable,0,ModeVtable0},Slot{ModeWeakVtable,0,ModeWeakVtable0},Slot{AroundVtable,AroundSelectSlot,AroundSelect}}){
        uint64_t v=0;
        if(!s.read(s.base+k.vt+8ull*k.slot,&v,8)||v!=s.base+k.fn)return "ride camera: a camera vtable differs from the pinned build";}
    auto rip=[&s](uint64_t at)->uint64_t{int32_t d=0;return s.read(s.base+at+1,&d,4)?s.base+at+5+int64_t(d):0;};
    if(!x){
        if(rip(CollFilterCall)!=s.base+FilterIgnorePlayer||rip(IgnoreParentThunk)!=s.base+IgnoreParent||rip(BuildParentCall)!=s.base+IgnoreParentThunk)
            return "ride camera: the camera collision cast's calls do not lead where expected";
        return {};
    }
    for(const auto& p:xboxCastSites)if(auto why=codepins::compare(s,p);!why.empty())return "ride camera: "+why;
    for(const auto& c:XboxCastCalls)if(auto why=callReaches(s,"the camera's inline player ignore",c,IgnoreWorld);!why.empty())return "ride camera: "+why;
    if(auto why=callReaches(s,"the camera filter build's ignore-list append",XboxParentAppend,FilterAppend);!why.empty())return "ride camera: "+why;
    if(auto why=callReaches(s,"the camera filter build's ignore-list sort",XboxParentSort,FilterSort);!why.empty())return "ride camera: "+why;
    return {};
}

#ifndef _WIN32
Api nativeApi(discovery::Sampler&,Published&){throw std::runtime_error("the passenger's camera requires the game");}
void uninstall(){}
bool detoursInstalled(){return false;}
#else
namespace {
// The first whole instructions at each detour's entry (no rip-relative operands), copied into the trampolines.
constexpr size_t FilterEntry=14,BuildEntry=16;
Published* published=nullptr;mod::ImageBase image={};
uint8_t *filterTrampoline=nullptr,*buildTrampoline=nullptr;bool xboxBuild=false;ParentOps parentOps;
codepatch::Group entries("ridecam");
bool installed=false;
using FilterFn=void(*)(uint64_t,uint64_t,uint32_t);using BuildFn=void(*)(uint64_t,uint64_t);using TreeFn=void(*)(uint64_t,uint64_t);
// The mod has no structured exception handling (MinGW): the vehicle is the one the feed validated this tick, and the detours act only within FeedFreshMs of it.
bool guardedCall(TreeFn f,uint64_t a,uint64_t b){f(a,b);return true;}
uint64_t nowMs(){return GetTickCount64();}
void filterDetour(uint64_t filter,uint64_t player,uint32_t layer){
    reinterpret_cast<FilterFn>(filterTrampoline)(filter,player,layer);
    if(!published)return;
    const uint64_t ret=reinterpret_cast<uint64_t>(__builtin_return_address(0));
    const bool fromCamera=ret>=image+CameraCodeLo&&ret<image+CameraCodeHi;
    if(ignoreTreeFor(*published,player,fromCamera,nowMs()))guardedCall(reinterpret_cast<TreeFn>(image+IgnoreEntityTree),published->vehicle.load(),filter);
}
// The Xbox build: the camera's four inline FilterIgnorePlayer calls are patched to come here (the same arguments as the world's
// entity-ignore they called); after it, the fed porter's camera gets the vehicle's tree too.
using WorldFn=uint64_t(*)(uint64_t,uint64_t,uint64_t,uint64_t);
uint64_t castDetour(uint64_t world,uint64_t entity,uint64_t filter,uint64_t flag){
    const uint64_t r=reinterpret_cast<WorldFn>(image+IgnoreWorld)(world,entity,filter,flag);
    if(published)
        if(const uint64_t mode=castModeOf(*published,filter)){
            const uint64_t player=*reinterpret_cast<const volatile uint64_t*>(mode+ModePlayer);
            if(ignoreTreeFor(*published,player,true,nowMs()))guardedCall(reinterpret_cast<TreeFn>(image+IgnoreEntityTree),published->vehicle.load(),filter);
        }
    return r;
}
void buildDetour(uint64_t mode,uint64_t filter){
    if(published&&ignoreParentFor(*published,mode,nowMs()))ignoreParentTree(parentOps,published->vehicle.load(),filter);
    reinterpret_cast<BuildFn>(buildTrampoline)(mode,filter);
}
uint8_t* trampoline(uint8_t*& piece,uint64_t at,size_t n){
    if(!piece)piece=codepatch::arena().take(64);
    if(!piece)throw std::runtime_error("ride camera trampoline allocation failed");
    std::memcpy(piece,reinterpret_cast<const void*>(at),n);
    const auto back=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(piece)+n,at+n);
    std::memcpy(piece+n,back.data(),back.size());codepatch::process().flush(piece,n+back.size());return piece;
}
}
Api nativeApi(discovery::Sampler& s,Published& pub){
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    auto q=[&s](uint64_t a,uint64_t& v){v=0;return a&&s.read(a,&v,8);};
    xboxBuild=codepins::buildName(s)=="xbox";
    published=&pub;image=s.base;
    Api a;
    auto valid=[s=&s,q](uint64_t mode,uint64_t porter)->bool{
        uint64_t vt=0,weak=0,pl=0,ctl=0,cur=0;
        if(!mode||!q(mode,vt)||vt!=s->base+ModeVtable||!q(mode+ModeWeakBias,weak)||weak!=s->base+ModeWeakVtable||!q(mode+ModePlayer,pl)||pl!=porter||!q(mode+ModeController,ctl)||!ctl)return false;
        return q(ctl+ControllerMode,cur)&&cur==mode+ModeWeakBias;};
    a.still=valid;
    a.mode=[s=&s,q,valid](uint64_t porter)->uint64_t{
        uint64_t ctl=0,weak=0;
        if(!porter||!q(porter+PorterController,ctl)||!ctl||!q(ctl+ControllerMode,weak)||weak<ModeWeakBias)return 0;
        const uint64_t m=weak-ModeWeakBias;return valid(m,porter)?m:0;};
    a.write=[](uint64_t m,const Feed& f)->bool{
        *reinterpret_cast<volatile uint16_t*>(m+ModeRequest)=f.parameter;
        *reinterpret_cast<volatile uint32_t*>(m+ModeFlags)=f.flags;
        volatile float* b=reinterpret_cast<volatile float*>(m+ModeManual);for(int k=0;k<4;++k)b[k]=f.base[k];
        volatile uint8_t* in=reinterpret_cast<volatile uint8_t*>(m+ModeInVehicle);*in=uint8_t(*in|InVehicleBit);
        if(f.haveYaw){
            volatile float* y=reinterpret_cast<volatile float*>(m+ModeYaw);for(int k=0;k<4;++k)y[k]=f.yaw[k];
            volatile uint8_t* g=reinterpret_cast<volatile uint8_t*>(m+ModeYawFlags);*g=uint8_t(*g|YawFlagBits);
        }
        return true;};
    a.cameraPoint=[s=&s](uint64_t v)->std::array<float,3>{
        std::array<float,3> p{};if(!v||!s->read(v+VehicleCameraPoint,p.data(),sizeof p))return {0,0,0};return p;};
    // OnRoad (the game's wheels-on-road check) is not called: the mod cannot catch a fault in it, and whether it is safe on a
    // display vehicle is a live check (game_offsets.md). The plain ride parameters are fed, as the partner does after a fault.
    a.onRoad=[](uint64_t){return false;};
    if(!installed){
        parentOps=ParentOps{};parentOps.xbox=xboxBuild;
        parentOps.whole=[](uint64_t v,uint64_t f){guardedCall(reinterpret_cast<TreeFn>(image+IgnoreParent),v,f);};
        parentOps.append=[](uint64_t f,uint64_t e){reinterpret_cast<TreeFn>(image+FilterAppend)(f,e);};
        parentOps.sort=[](uint64_t b,uint64_t e){reinterpret_cast<TreeFn>(image+FilterSort)(b,e);};
        parentOps.read=[](uint64_t at,void* out,size_t n){std::memcpy(out,reinterpret_cast<const void*>(at),n);return true;};
        trampoline(buildTrampoline,image+CameraFilterBuild,BuildEntry);
        std::string why;
        auto patch=[&](const char* what,uint64_t at,uint64_t to,size_t n){return codepatch::code(what,at,codepatch::jump(codepatch::Jump::Rax12,at,to,n));};
        std::vector<codepatch::Item> items={patch("camera filter build",image+CameraFilterBuild,reinterpret_cast<uint64_t>(&buildDetour),BuildEntry)};
        if(!xboxBuild){
            trampoline(filterTrampoline,image+FilterIgnorePlayer,FilterEntry);
            items.push_back(patch("filter ignore player",image+FilterIgnorePlayer,reinterpret_cast<uint64_t>(&filterDetour),FilterEntry));
        }else{
            // The camera's own calls: each `call IgnoreWorld` becomes `call pad`, the pad jumps to castDetour (same arguments).
            uint8_t* pad=codepatch::arena().take(16);
            if(!pad)throw std::runtime_error("ride camera pad allocation failed");
            const auto to=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(pad),reinterpret_cast<uint64_t>(&castDetour));
            std::memcpy(pad,to.data(),to.size());codepatch::process().flush(pad,to.size());
            for(const auto& site:XboxCastCalls){
                const uint64_t at=s.base.only(site);
                uint8_t was[5]={};
                if(!codepins::read(s,at,was,5))throw std::runtime_error("ride camera: a cast site is not readable");
                const auto call=codepatch::jump(codepatch::Jump::Call5,at,reinterpret_cast<uint64_t>(pad),5);
                if(call.empty())throw std::runtime_error("ride camera: the cast pad is out of reach of a call");
                items.push_back(codepatch::code("camera cast player ignore",at,call,std::vector<uint8_t>(was,was+5)));
            }
        }
        if(!entries.apply(items,why))throw std::runtime_error(why);
        installed=true;
    }
    return a;
}
void uninstall(){if(!installed)return;installed=false;if(published){published->enabled.store(false);published->clear();}entries.restore();}
bool detoursInstalled(){return installed;}
#endif
}
