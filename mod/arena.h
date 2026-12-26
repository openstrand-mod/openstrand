#pragma once
// A job's places in the world while it is played: the capture zones in the colour of who holds them, the next place to go, drawn on
// the ground by the overlay (overlay.h). Pure: the job and what the runner knows in, rings and labels out (docs/reference/features/overlay.md).
#include "jobs.h"
#include "overlay.h"
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::arena {
using Ground=std::function<double(double x,double y,double z)>;   // game axes: the ground's height near z (z itself when unknown)
// The edge of each round thing on the ground, looked up once per place: at most `budget` looks a step, flat until then.
class Rims {
public:
    explicit Rims(Ground g={}):ground_(std::move(g)){}
    std::vector<overlay::Vec3> of(const std::string& id,const overlay::Vec3&,double r,unsigned& budget);
    const Ground& ground() const {return ground_;}
    template<class Alive> void keep(const Alive& alive){for(auto i=rims_.begin();i!=rims_.end();)i=alive.count(i->first)?std::next(i):rims_.erase(i);}
private:
    Ground ground_;struct Rim { double x=0,y=0,z=0,r=0;std::vector<overlay::Vec3> points; };std::map<std::string,Rim> rims_;
};
constexpr double FarMetres=700;      // further away a place is only on the game's own HUD
struct Facts {
    const jobs::Job* job=nullptr;bool ready=false;                       // ready: not started yet, its start is shown
    std::vector<jobs::ZoneNow> zones;                                    // one for each area of the job
    std::optional<std::pair<std::string,jobs::Point>> next;unsigned nextRadius=0;   // where to go now
    std::optional<std::pair<jobs::Point,unsigned>> then;                  // and after that: which way to leave it
    bool tour=false;                                                     // seen from the air before it is played: all its places, with their names
    overlay::Vec3 eye{};                                                 // the camera
    const jobs::Area* base=nullptr;                                      // his own (jobs::Runner::base)
    struct Crate { unsigned side=0;overlay::Vec3 at{};raid::Is is=raid::Is::Home;std::string by;bool own=false,his=false;unsigned left=0; };   // by: who has it; own: of his side; his: he has it; left: seconds until one that lies goes home by itself
    std::vector<Crate> crates;                                           // that the sides steal from each other (raid.h)
    bool nextTalks=false;                                                // where to go now is somebody to talk to
};
bool signs(const jobs::Job&,const overlay::Vec3& eye,overlay::Scene&,const std::function<std::string(const std::string&)>& live={});   // the words that stand in it (signkinds.h), as far as they can be read; false: none of them
bool doors(const jobs::Job&,const overlay::Vec3& eye,overlay::Scene&,const std::function<std::string(const std::string&)>& beyond);   // the portals of the places that stay; beyond: what one that leads to another place is called, by its id
class Painter {
public:
    explicit Painter(Ground g={}):rims_(std::move(g)){}
    bool paint(const Facts&,overlay::Scene&);                            // false: nothing near enough to show, and nowhere to go
private:
    std::map<std::string,std::vector<overlay::Vec3>> edges_;Rims rims_;
};
}
