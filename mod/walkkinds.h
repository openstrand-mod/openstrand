#pragma once
// How a person of a job walks (docs/design/people.md): the words of the document. Where they are at which moment is strolls.h, how it looks is walking.h. Header-only and pure. A name that jobs have used stays.
#include <cstddef>
#include <cstdint>
#include <string>
namespace mod::walkkinds {
struct Kind { const char* id;const char* title;const char* what; };
inline constexpr Kind Kinds[]={{"about","Walks about","Here and there around their place, with a rest now and then."},{"route","Walks a route","From one of their points to the next. Place them with Patrol point."},{"along","Comes along","With whoever talked to them, wherever they go."}};
struct Pace { const char* id;const char* title;double metres; };                    // a second
inline constexpr Pace Paces[]={{"walk","Walks",1.35},{"hurry","Hurries",2.1},{"run","Runs",3.9}};
inline int kind(const std::string& id){for(size_t i=0;i<sizeof Kinds/sizeof *Kinds;++i)if(id==Kinds[i].id)return int(i);return -1;}   // -1: no such one
inline int pace(const std::string& id){for(size_t i=0;i<sizeof Paces/sizeof *Paces;++i)if(id==Paces[i].id)return int(i);return -1;}
constexpr unsigned WithinMin=2,WithinMax=60,WithinDefault=8,WaitMax=600;            // metres around their place; seconds of rest at each end of a route
struct Walks {
    std::string as,pace="walk",path;unsigned within=WithinDefault,wait=0,answer=0;bool told=false,guides=false;   // as: "" they stay; path: of the route (jobs.h Path); told: only once they were heard out, with that answer (0: with any); guides: on a route they wait for whoever sent them, and hurry when that one does
    bool any() const {return !as.empty();}
    double metres() const {const int i=walkkinds::pace(pace);return Paces[i<0?0:i].metres;}
    bool operator==(const Walks& o) const {return as==o.as&&pace==o.pace&&path==o.path&&within==o.within&&wait==o.wait&&answer==o.answer&&told==o.told&&guides==o.guides;} };
}
