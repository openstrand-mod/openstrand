#pragma once
// The ways a piece of scenery may move in a job (docs/design/moving.md), by name, with what a player sets, and the motion (motion.h) that makes. Header-only and pure.
// A name is part of a job's text: one that players have used stays.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include "escort.h"
#include "track.h"
namespace mod::motion {
enum class How : uint8_t { Still, Slide, Round, Route };
enum class Axis : uint8_t { Up, Ahead, Side };                     // what it turns about: upright (a door, a carousel), the way it faces (a windmill), across that (a drawbridge, a wheel)
enum class Hinge : uint8_t { Middle, Left, Right, Front, Back };   // where that goes through it: an edge's is at its foot when it is not upright
struct Motion {
    How how=How::Still;Axis axis=Axis::Up;Hinge hinge=Hinge::Middle;
    int ahead=0,side=0,up=0;                   // Slide: how far, decimetres as the piece faces (back, to its left and down are less than 0). Round: where the middle of its circle is
    int turn=0;                                // Slide: degrees it turns on the way. Round: degrees in `seconds`, 360 a whole round; less than 0: the other way
    unsigned seconds=4,wait=0,after=0;         // one way (or a round); how long it rests at both ends; when it begins
    bool told=false;                           // only when a trigger says so
    std::shared_ptr<const track::Track> track; // Route: along this one, `pace` metres a second, up and down as it goes unless it stays level. Its rests are `wait`
    std::shared_ptr<track::Bed> bed;           // the land along it, once somebody is near enough to see that: what does not stay level goes over it,
    double wheels=2.5;                         // so many metres from its middle to its wheels, before and behind
    double pace=4;bool level=false,train=false;   // train: it follows the route by itself, as far ahead or behind as it stands to the beginning; else it stands to the route as it does there, all the way
};
}
namespace mod::movekinds {
using motion::Axis;using motion::Hinge;using motion::How;
// shifts: it goes on, to the side and up; turns: by so many degrees on the way; ends: it has two of them, and a hinge at one or the other edge.
struct Kind { const char* id;const char* title;const char* what;How how;Axis axis;Hinge near,far;int turn;bool shifts; };
inline constexpr Kind Kinds[]={
    {"slide","There and back","It goes to another place and comes back: a platform, a lift, a wall that sinks away.",How::Slide,Axis::Up,Hinge::Middle,Hinge::Middle,0,true},
    {"door","Like a door","It swings open about its left or its right edge.",How::Slide,Axis::Up,Hinge::Left,Hinge::Right,90,false},
    {"bridge","Like a drawbridge","It tips up about its back or its front edge.",How::Slide,Axis::Side,Hinge::Back,Hinge::Front,90,false},
    {"round","Round and round","It turns about its middle, or goes in a circle.",How::Round,Axis::Up,Hinge::Middle,Hinge::Middle,360,false},
    {"mill","Like a mill","It turns like the arms of a windmill, seen from the front.",How::Round,Axis::Ahead,Hinge::Middle,Hinge::Middle,360,false},
    {"wheel","Like a wheel","It rolls over and over on the spot.",How::Round,Axis::Side,Hinge::Middle,Hinge::Middle,360,false},
    {"route","Along a route","It goes along a route you draw: a ferry, a train, an island on its way.",How::Route,Axis::Up,Hinge::Middle,Hinge::Middle,0,false}};
inline const Kind* find(const std::string& id){for(auto& k:Kinds)if(id==k.id)return &k;return nullptr;}
constexpr unsigned PaceMin=5,PaceMax=600,PaceDefault=40;                                      // along a route: decimetres a second
constexpr int ShiftMax=2000,TurnMax=360;constexpr unsigned SecondsMin=1,SecondsMost=600,SecondsDefault=4;   // decimetres, degrees
// What a job says of a piece. on, side, up: decimetres as the piece faces; for one that goes in a circle, on: how far from it the middle of the circle is.
// wait: how long it rests at both ends. told: a trigger of the job tells it to move, and then it moves only when it is told (it is not written: the trigger says it). It goes
// there, rests so long and comes back; with no rest it stays, and comes back when it is told again; one that goes round does so for that long, with 0 until it is told again.
struct Moves {
    std::string as;int on=0,side=0,up=0,turn=0;bool far=false;unsigned seconds=SecondsDefault,wait=0,after=0;bool told=false;
    std::string path;unsigned pace=PaceDefault,with=0;bool level=false,train=false;              // with: it only goes on while somebody is that near to it (escort.h, metres; 0: by itself), once, to the end of its route. Along a route: which of the job's paths, how fast, whether it stays level where that goes up or down, and whether it follows it by itself like the cars of a train
    bool any() const {return !as.empty();}
    bool operator==(const Moves& o) const {return as==o.as&&on==o.on&&side==o.side&&up==o.up&&turn==o.turn&&far==o.far&&seconds==o.seconds&&wait==o.wait&&after==o.after&&told==o.told&&path==o.path&&pace==o.pace&&level==o.level&&train==o.train&&with==o.with;}
    bool operator!=(const Moves& o) const {return !(*this==o);} };
inline bool round(const Moves& m){const auto* k=find(m.as);return k&&k->how==How::Round;}
inline bool routed(const Moves& m){const auto* k=find(m.as);return k&&k->how==How::Route;}
inline motion::Motion motionOf(const Moves& m){
    motion::Motion v;const auto* k=find(m.as);if(!k)return v;
    v.how=k->how;v.axis=k->axis;v.hinge=m.far?k->far:k->near;v.turn=m.turn;v.seconds=std::max(1u,m.seconds);v.wait=m.wait;v.after=m.after;v.told=m.told;v.pace=m.pace*.1;v.level=m.level;v.train=m.train;
    if(k->shifts){v.ahead=m.on;v.side=m.side;v.up=m.up;}else if(k->how==How::Round&&k->axis==Axis::Up)v.ahead=m.on;
    return v;}
// How fast its quickest edge goes, metres a second; reach: from its middle to its corner.
inline double fastest(const Moves& m,double reach){
    const auto* k=find(m.as);if(!k)return 0;
    if(k->how==How::Route)return m.pace*.1;
    const double by=std::hypot(double(m.on),double(m.side),double(m.up))*.1,turn=std::abs(m.turn)*3.14159265358979/180,s=std::max(1u,m.seconds);
    return k->how==How::Round?turn/s*(reach+by):1.5707963/s*(by+turn*reach*(k->near==Hinge::Middle?1:2));}
// The same as a thing's options in the Strandbox: only what is not as its kind begins.
using Options=std::map<std::string,std::string>;
inline Moves read(const Options& o){
    Moves m;const auto i=o.find("moves");const auto* k=i==o.end()?nullptr:find(i->second);if(!k)return m;
    m.as=k->id;const auto n=[&](const char* key,int none){const auto x=o.find(key);return x==o.end()?none:std::atoi(x->second.c_str());};
    m.on=n("moveon",0);m.side=n("moveside",0);m.up=n("moveup",0);m.turn=n("moveturn",k->turn);m.far=n("movefar",0)!=0;m.seconds=unsigned(std::clamp(n("movefor",int(SecondsDefault)),int(SecondsMin),int(SecondsMost)));
    m.wait=unsigned(std::clamp(n("moverest",0),0,int(SecondsMost)));m.after=unsigned(std::clamp(n("moveafter",0),0,int(SecondsMost)));
    if(k->how==How::Route){const auto p=o.find("path");if(p!=o.end())m.path=p->second;m.pace=unsigned(std::clamp(n("movepace",int(PaceDefault)),int(PaceMin),int(PaceMax)));m.level=n("movelevel",0)!=0;m.train=n("movetrain",0)!=0;if(const int w=n("movewith",0);w>0)m.with=unsigned(std::clamp(w,int(escort::NearMin),int(escort::NearMost)));}
    return m;}
inline void write(Options& o,const Moves& m){
    for(const char* key:{"moves","moveon","moveside","moveup","moveturn","movefar","movefor","moverest","moveafter","movepace","movelevel","movetrain","movewith","path"})o.erase(key);
    const auto* k=find(m.as);if(!k)return;
    o["moves"]=m.as;const auto put=[&](const char* key,int v,int none){if(v!=none)o[key]=std::to_string(v);};
    put("moveon",m.on,0);put("moveside",m.side,0);put("moveup",m.up,0);put("moveturn",m.turn,k->turn);put("movefar",m.far,0);put("movefor",int(m.seconds),int(SecondsDefault));put("moverest",int(m.wait),0);put("moveafter",int(m.after),0);
    if(k->how==How::Route){if(!m.path.empty())o["path"]=m.path;put("movepace",int(m.pace),int(PaceDefault));put("movelevel",m.level,0);put("movetrain",m.train,0);put("movewith",int(m.with),0);}}
// One of a kind as it begins: a slide goes about as far as the piece is long.
inline Moves fresh(const std::string& as,double along){
    Moves m;const auto* k=find(as);if(!k)return m;
    m.as=as;m.turn=k->turn;m.seconds=k->how==How::Round?10:SecondsDefault;
    if(k->shifts)m.on=std::clamp(int(along+.5),3,20)*10,m.wait=2;
    return m;}
}
