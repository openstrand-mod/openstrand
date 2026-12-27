#pragma once
// Places that stay in a server's world (docs/reference/features/places.md): the homes of players, and the hub. A place is made in the Strandbox like a job, and of
// that draft what stands by itself is kept: buildings, scenery, lamps, signs, portals and people, on the ground around its start. Nothing in it moves, attacks, gives or
// takes anything. Pure; the server (../world/places.cpp) and the game read a place with this one function, so what one takes the other shows.
#include "jobs.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::places {
constexpr double HomeMetres=60,HubMetres=200,GapMetres=20;                     // how far from its middle something may stand; so much land is free between two
constexpr unsigned ThingsMost=300,PeopleMost=12;                               // in one place: everybody near it has all of it in their game
struct Made { jobs::Job job;unsigned left=0; };                                // left: how many things of the draft do not stay in a place
bool stays(const jobs::Object&);
// Of a draft (ready as a job or not) the place it makes; nullopt with why, in the player's words.
std::optional<Made> of(const jobs::Job& draft,double metres,std::string* why=nullptr);
std::optional<Made> read(const std::string& document,double metres,std::string* why=nullptr);   // a document or a DSJ1- string
bool free(double x,double z,double metres,double otherX,double otherZ,double otherMetres);       // two places next to each other
// What a server tells of one place, and what of all of them is near enough to be shown.
struct Listed { std::string id,name,by;bool hub=false,mine=false;int64_t version=0;unsigned region=0;jobs::Point at;double metres=HomeMetres,away=-1;bool crew=false,may=false;std::string last={}; };   // away: metres from him, -1 not known; crew: open to its maker's crew; may: he may change it; last: who of them did last
constexpr double ShowMetres=900,DropMetres=1100;                               // fetched and shown within the first of its middle, gone beyond the second
constexpr size_t ShownMost=12;                                                 // the nearest
std::vector<const Listed*> near(const std::vector<Listed>&,const jobs::Point& me,unsigned region,const std::vector<std::string>& shown);
// Where a portal takes whoever goes in, if it has no other in its place: out of a home to the hub, out of the hub to one of the homes on this map (another one every BeyondMs, the same for
// everybody: whoever goes in together comes out together). from: the place it stands in; nullptr: there is nowhere to go yet.
constexpr int64_t BeyondMs=600000;
const Listed* beyond(const std::vector<Listed>&,const std::string& from,unsigned region,int64_t clockMs,const std::function<bool(const std::string&)>& hidden={});
// All that stands in them as one job for whoever shows jobs: its things are named PLACE/THING.
jobs::Job together(const std::vector<std::pair<std::string,const jobs::Job*>>&);
// Something of a place stands where something of the job is (its start, end, checkpoints, areas, route or things): whoever has that job does not see the place meanwhile, or the
// one stood in the other (v0.11.0: the hub on the ground of 25 jobs). A place next to a job, or between two of its ends, stays.
constexpr double WayMetres=8;                                                  // that much room around each
bool inTheWay(const jobs::Job& place,const jobs::Job& played);
}
