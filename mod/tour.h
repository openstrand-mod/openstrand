#pragma once
// The flight along a job before it is played for the first time (docs/reference/features/overlay.md "The flight along a job"; config
// `job_tour`): the camera leaves Sam, follows the way of the job from its start to its end and comes back. Pure: the job and the
// ground's height in, a view for every moment out; mod_runtime_flycam.cpp flies it.
#include "flycam.h"
#include "jobs.h"
#include <functional>
#include <string>
#include <vector>
namespace mod::tour {
using Ground=std::function<double(double x,double y,double z)>;          // game axes: the ground near z, z itself when unknown
constexpr double LeaveMs=1400,BackMs=1300,ShortestMs=4500,LongestMs=13000,PaceMetres=62,TurnPerSecond=1.5;   // metres a second, on a way neither short nor long; radians a second at most
constexpr double ReachMetres=1200;                                        // further from the start the world is not there to be shown
// The places it goes past, in the order they are met: the start, checkpoints, zones, what lies or waits there, the end.
std::vector<flycam::Vec3> places(const jobs::Job&);
class Flight {
public:
    Flight()=default;
    // from: the view it leaves and comes back to. No flight (`length` 0) for a job that lies all in one place.
    Flight(const jobs::Job&,const flycam::View& from,const Ground&);
    double length() const {return over_;}                                 // ms, 0 none
    flycam::View at(double ms) const;
private:
    flycam::View along(double metres) const;                              // over the way, looking down it
    flycam::Vec3 way(double metres) const;
    flycam::View from_;std::vector<flycam::Vec3> way_;std::vector<double> to_;std::vector<flycam::View> views_;std::vector<double> when_;double all_=0,fly_=0,over_=0;   // to_: metres to each point of the way; views_: along it, evenly, its turns evened out; when_: ms to each, slower where it turns
};
std::string facts(const jobs::Job&,jobs::Mode);                          // "Race, 5 checkpoints, 1.2 km"
}
