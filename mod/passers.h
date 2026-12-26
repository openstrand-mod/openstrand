#pragma once
// People on the way (docs/reference/features/passers.md): on the paths players really walked, somebody walks now. A path is kept by the server without a name
// (../world/passers.cpp); who is on it, what they say and where they are at a moment follow from the path and the server's clock alone, so that all games show
// the same person at the same place. Pure. Points as in jobs: x and z on the map, y up.
#include "jobs.h"
#include <optional>
#include <string>
#include <vector>
namespace mod::passers {
constexpr double ShortestM=140,LongestM=420,StraightM=90,StepMost=16;          // how long a path is, how far apart its ends are, how far it is from one point to the next at least once
constexpr size_t PointsMost=48;
constexpr double Steepest=.75,GapM=60;                                         // metres up for each on the ground; so near another path nobody needs a second one
// A path as somebody sends it: usable, or why not.
bool usable(const std::vector<jobs::Point>&,std::string* why=nullptr);
double metres(const std::vector<jobs::Point>&);
double apart(const std::vector<jobs::Point>&,double x,double z);               // metres from there to the nearest point of the path
bool beside(const std::vector<jobs::Point>& a,const std::vector<jobs::Point>& b);   // most of `a` runs along `b`: the same way
// What he walks, taken down: a path comes out when he has gone far enough on foot, or stops after a good piece.
class Trodden {
public:
    std::optional<std::vector<jobs::Point>> at(const jobs::Point&,bool onFoot,uint64_t now);   // each tick; onFoot: nothing carries him, throws him or hunts him
    void drop(){way_.clear();metres_=0;}
private:
    std::optional<std::vector<jobs::Point>> done();
    std::vector<jobs::Point> way_;double metres_=0;jobs::Point last_;uint64_t lastAt_=0,movedAt_=0;
};
struct Way { std::string id;unsigned region=0;std::vector<jobs::Point> points; };   // as the server keeps it
constexpr double ShowM=450,DropM=650;constexpr int64_t TurnMs=3*3600*1000;     // a path is walked by somebody else after so long
std::vector<const Way*> near(const std::vector<Way>&,const jobs::Point& me,unsigned region,const std::vector<std::string>& shown,size_t most);
// A number, a name and a body that follow from a seed alone.
uint64_t mixed(uint64_t seed,unsigned which);std::string nameOf(uint64_t seed,unsigned which);std::string bodyOf(uint64_t seed,unsigned which);
constexpr unsigned FavourAnswer=2;                                             // of what one can say to them: "Can I take something along for you?" (favours.h)
// Who walks there now, as things of one job for whoever shows people: PATH/p, and the route PATH/r they go to and fro on.
jobs::Job walking(const std::vector<const Way*>&,int64_t serverMs);
}
