#pragma once
// The places a job may set where the world pulls another way (jobs.h Object, asset NAME; how large it is is the object's spread): what each
// is called and what can be set on it. What they do is field.h. And what a vehicle of the job may have besides its engine (machine.h).
// Header-only and pure: the game, the server and the launcher read jobs with it.
#include <cstdint>
#include <string>
namespace mod::forcekinds {
enum class Id : uint8_t { Light, Heavy, Well, Burst, Lift, Wind, Pad, Cannon, Portal };
// strength: weight in percent (the first two), metres a second (a well, a push, winds), metres it throws (a pad, a cannon), how quick one comes out of it, percent of one's speed (a portal); aimed: it has a direction.
struct Kind { const char* name;Id id;const char* title;unsigned radius,strength,low,high;bool aimed; };
inline constexpr Kind Kinds[]={
    {"low_gravity",Id::Light,"Low gravity",40,17,0,90,false},{"high_gravity",Id::Heavy,"High gravity",40,250,110,600,false},{"well",Id::Well,"Gravity well",35,14,2,60,false},
    {"repulsor",Id::Burst,"Repulsor",25,18,2,60,false},{"updraft",Id::Lift,"Updraft",12,12,2,40,false},{"slipstream",Id::Wind,"Slipstream",15,25,2,120,true},{"launch_pad",Id::Pad,"Launch pad",4,120,10,1000,true},{"cannon",Id::Cannon,"Cannon",3,250,30,1000,true},
    {"portal",Id::Portal,"Portal",3,100,25,500,true}};
inline const Kind* find(const std::string& n){for(auto& k:Kinds)if(n==k.name)return &k;return nullptr;}
inline const Kind& of(Id i){return Kinds[size_t(i)];}
inline bool steep(Id i){return i==Id::Pad||i==Id::Cannon;}   // it has a tilt: how steeply it throws
constexpr unsigned Most=64,RadiusMin=2,RadiusMax=500,TiltMax=85,TiltDefault=45;
constexpr unsigned PortalWide=20;constexpr int PortalTilt=90,PortalHigh=5000;         // a portal (portals.h): how wide it can be; its front level, up (it lies on the ground) or down; its lower edge so many decimetres over the ground
constexpr unsigned JetsMax=100,JetsDefault=26,WheelsMin=5,WheelsMax=80,WheelsOwn=10;   // jets: metres a second each second; wheels: tenths of their own size
constexpr unsigned TrainMost=20;                                                     // wagons in tow (train.h)
constexpr unsigned SizeMin=25,SizeMax=600,GiantMin=150,GiantMax=800;                  // how large everyone is, and one of them, percent (giant.h)
constexpr unsigned LeapMin=10,LeapMax=1000,AgainMax=5;                                // a whole leap, metres; leaps in the air
constexpr unsigned StrandMin=20,StrandMax=300,StrandDefault=120;                      // how far a strand reaches, metres (leap.h)
constexpr unsigned TiedMin=5,TiedMax=60,TiedDefault=15;                              // the rope from one player to the next, metres (tether.h)
constexpr unsigned PainMin=10,PainMax=100;                                           // how much of what one loses of his blood the others lose, percent (pain.h)
constexpr unsigned ShoveMin=3,ShoveMax=100,ShoveDefault=12;                           // how far whoever is shoved flies, metres (shove.h)
}
