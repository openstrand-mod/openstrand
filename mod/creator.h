#pragma once
// What the Strandbox creator offers and shows: every thing that can be placed with its icon and a line about it, whole jobs to
// begin with, the settings of what is chosen, and the picture made of it all (overlay.h). Pure: the draft and the hand in, a
// scene out; the runtime gives it the game's places, and overlay_shot.cpp made-up ones.
#include "flyedit.h"
#include "pickkinds.h"
#include "jobclient.h"
#include "jobeditor.h"
#include "overlay.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::creator {
struct Kind { std::string id,name,text,tag;uint16_t icon=0;uint32_t tint=0xffffffff;std::string shelf; };
const std::vector<Kind>& kinds();                       // in the order of the shelves; what this build cannot make is not in it
// The game's own songs (music.h), a shelf of their own: known once the world is loaded. true: they are other ones than before (a hand made
// before that has the old shelf).
struct Song { unsigned id=0;std::string title,artist;unsigned seconds=0; };
bool songs(std::vector<Song>);
const std::vector<Song>& songs();
// What he has published on this server (id, name): what another job of his can come after. Told by the finder's list.
void published(std::vector<std::pair<std::string,std::string>>);
std::string songName(unsigned id);                      // "Bones, LOW ROAR"; "Song 22" when it is not known here
const Kind* find(const std::string& id);
const std::vector<overlay::Shelf>& shelves();
std::vector<flyedit::Item> items();
std::vector<flyedit::Item> mine(const jobeditor::Editor&);   // the player's own things (kits.h), for the shelf "My things"
std::vector<std::string> bar();                         // the nine at hand in the beginning
// A whole job to begin with ("start:race"): its parts around the point aimed at, `ahead` metres the way the camera looks and `aside`
// to its right. what "": only the lines of `then`; they follow the part, which is the chosen one then.
// turn: the way it stands, degrees clockwise from the way the camera looks, -1 as anything placed.
struct Part { std::string what;double ahead=0,aside=0;std::vector<std::string> then={};int turn=-1,lift=0;bool level=false,apart=false; };   // lift: scenery on top of other scenery, decimetres; level: over the ground at the place he points at, not over its own; apart: level with the others that are, on the lowest ground under any of them (a room further along)
std::vector<Part> parts(const std::string& id);
// "start:surprise": another whole job for every number, for someone who has no idea yet: what it is about, where things are, who is in the way, the
// weather and a song. Only what this build and this game have.
std::vector<Part> surprise(uint32_t number);
void deal(uint32_t number);   // which one `parts` gives from now on: what is seen in the hand is what is placed
inline bool whole(const std::string& id){return id.rfind("start:",0)==0;}
// Several things that stand together, in one go and joined ("scene:camp"): a camp, a street, a trench. As often as he likes.
inline bool together(const std::string& id){return id.rfind("scene:",0)==0;}
// Where a part goes for someone who points at `at` and looks `heading` degrees, and the line that puts it there on this ground.
jobs::Point spot(const Part&,const jobs::Point& at,double heading);
int facing(const Part&,double heading);
std::vector<std::string> lines(const Part&,const jobs::Point& on,double heading);
// How much higher a ring that lies flat has to hang, or the land would stick out of it: on a slope the highest under it counts. 0: none does.
using Land=std::function<std::optional<double>(double x,double z)>;   // the ground there; nothing where it is not loaded
double overLand(double x,double z,double height,double radius,const Land& ground);
// What stands on it: at one place the land itself and how high anything there reaches (a roof, the top of a rock), and whether one sees from one place to another past all of it (the land does not count). Empty: nobody looks.
struct Built {
    struct Reach { double land=0,top=0; };
    std::function<std::optional<Reach>(double x,double z)> reach;std::function<bool(const jobs::Point&,const jobs::Point&)> free; };
// How a ready job or a scene lies on this land, the way it is turned (metres). up: how far what is level has to be raised, or the land sticks out of its floors; in: how far what hangs high up, and every gate, ring and route
// that is level, is in the land; step: how much lower the land is beside its lowest floor than it was made for; apart: where what is level by itself stands, and how much higher the land is on its other side (rise).
// shut: so many of its parts would be in a building, under its roof or up on it (what is near him may be under one, if he is himself); unseen: from its start the first goal is behind one;
// under: he stands under a roof himself, and so much of the way there still is (0 to 1; 1 through a wall).
struct Lie { double heading=0,up=0,in=0,step=0,rise=0;std::optional<double> apart;unsigned shut=0;bool unseen=false;double under=0;
    static constexpr double Bears=.8,Wall=2;            // more than that he sees, or cannot get up on it; and with more he steps over the walls of a strongroom
    double tight() const {return std::max(0.,up-Bears)+3*std::max(0.,in-up)+2*std::max(0.,step+up-Bears)+std::max(0.,rise-Wall)+2*shut;}
    double steep() const {return tight()+(unseen?1:0)+under;} };   // 0: it has room there, and he sees where to begin
Lie lie(const std::vector<Part>&,const jobs::Point& at,double heading,const Land&,const Built& ={},double most=1e18);   // most: no need to go on once it is steeper than that
// Turned as little as it takes to have room: what is level (up in the air, on platforms) over the land, all of it beside what is built; where it has none, the best there is.
Lie room(const std::vector<Part>&,const jobs::Point& at,double heading,const Land&,const Built& ={});
// The same a little at a time, for what is in the hand: `more` tells whether there is time for another try. turns: false for a scene, which stands the way he looks.
class Room {
public:
    void begin(std::vector<Part>,const jobs::Point& at,double heading,bool turns=true);
    bool step(const Land&,const std::function<bool()>& more,const Built& ={});   // true once it is found
    bool done() const {return try_<0;}
    const Lie& found() const {return best_;}
private:
    std::vector<Part> parts_;jobs::Point at_{};double heading_=0,least_=0;int try_=-1;bool turns_=true;Lie best_;
};
// The settings of what is chosen, else the job's own.
struct Setting { overlay::Row look;std::string help,less,more,write; };   // write: it is words: this one is written then (`set field ...`)
std::vector<Setting> settings(const jobeditor::Editor&);
// ---- The picture ----
using Ground=std::function<double(double x,double y,double z)>;   // game axes: the ground's height near z (z itself when unknown)
// The shelf "Save and share": what can be done with this job, and the saved ones (file names). why: publishing is not possible here now, "" it is.
struct Deed { std::string id;overlay::Card card; };
// tryWhy: the same for trying it with others first.
// With others (buildalong.h): whether he builds with others now, whose job it is, who they are; and the jobs others build now, which he may join.
struct Along { bool on=false,mine=true;std::string by;std::vector<std::string> with;std::vector<jobclient::Building> open; };
// Whether what lies open may stay in this world for good (places.h): why not, "" it may; in the place of which of his homes, and whether it is that one that lies open.
struct Stay { std::string why="-",id,name;bool open=false,owner=false,crews=false;std::string hub; };   // why "-": no word of it (no server); crews: it is somebody's of his crew; owner: of the server, who makes its hub too; hub: what that is called now
std::vector<Deed> deeds(const jobeditor::Editor&,const std::vector<std::string>& saved,const std::string& why,const std::string& tryWhy={},const Along& along={},const Stay& stay={});
// Everything the job has, one card each (ids "do:see ID"), in the order it is met: what it is, what brings it, how far from `from`.
std::vector<Deed> placed(const jobeditor::Editor&,const flyedit::Point& from);
std::vector<flyedit::Item> deedItems(const std::vector<Deed>&);
// What this trigger does and why, for whoever tries the job: "3 MULE, in 10 s: the others are beaten". "" when it does nothing worth telling.
std::string because(const jobs::Job&,const std::string& trigger,unsigned picked=0);   // picked: of several, which came (from 1)
// Words to choose from instead of typing them (a controller has no letters): names for this job, for a thing of it or of the player's own, messages.
// They fit the job as it is, and another job begins with another one.
enum class Words : uint8_t { Job, Thing, Own, Message, Says, Calls, Answers, Signs };
std::vector<std::string> ideas(const jobeditor::Editor&,Words,bool whole=false);   // whole: for a job, names that a table of words can have (another language)
struct View {
    std::vector<Deed> deeds;
    const jobeditor::Editor* editor=nullptr;const flyedit::Hand* hand=nullptr;flyedit::Aim aim;flyedit::Seen seen;bool pad=false;
    overlay::Vec3 eye{};double heading=0,turn=0;        // the camera, game axes; heading: the way it looks, degrees, 0 north; turn: how far from there the job in the hand is turned to have room
    struct Builder { std::string name;overlay::Vec3 at{};double heading=0;std::vector<std::string> chosen; };
    std::vector<Builder> builders;                      // who builds along: where they look from and what they have chosen
    std::string say;bool good=false;uint64_t saidAt=0;std::string asks,typed,waiting;bool cursor=false;float cx=0,cy=0;overlay::Steps steps;
    std::set<std::string> drawn={};                     // things to pick up whose own mesh the game draws there, by their ids ("in the hand"): the picture adds only light
};
class Painter {
public:
    explicit Painter(Ground g={},Ground land={}):ground_(std::move(g)),land_(std::move(land)){}   // land: the land itself, without what stands on it: the edge of a piece of scenery lies there, or it climbs over the piece
    overlay::Scene paint(const View&);
private:
    Ground ground_,land_;
    struct Rim { double x=0,y=0,z=0,r=0;std::vector<overlay::Vec3> points; };
    std::map<std::string,overlay::Vec3> eyes_;          // where each builder is drawn, on the way to where he was last seen
    std::map<std::string,Rim> rims_;                    // the edge of each round thing on the ground, made once per place
    std::vector<overlay::Vec3> rim(const std::string& id,const overlay::Vec3&,double r,unsigned& budget,bool land);
};
}
