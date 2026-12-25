#pragma once
// The Strandbox scene: everything a job places, as one list of objects, and every way to change it. The free camera, the
// in-game panels, the web editor and later editing together all change a scene through the same few edits, so each can be
// undone, done again and sent to another game.
//
// An object is a thing with a place: the start, the finish, a checkpoint, an area, a group of enemies or a boss, and later
// a structure, a vehicle, cargo or a sign. What it is stands in `asset`; what it is told in `options`. A trigger names
// objects by id; an object never needs a trigger to exist.
//
// An edit is the objects it changed, before and after (Change). Undo puts the befores back, redo the afters, and another
// game takes the afters: there is no second description of an edit that could disagree with the first.
//
// Pure: no game, no files, no clock. Axes: the presence axes of route.h (x and z on the ground, y up, metres).
#include "route.h"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
namespace mod::scene {
using Point=route::Point;
enum class Kind : uint8_t { Start, Finish, Checkpoint, Area, Enemy, Structure, Cargo, Vehicle, Patrol, Weather, Force, Person, Camera, Pick, Sign };   // Sign: words (signkinds.h), `lift` decimetres over `at`; Pick: something to pick up (pickkinds.h), `lift` decimetres over `at`; Camera: `at` is where it is itself, high up or not (shotkinds.h); Patrol: one point of a patrol route ("r1.2"), made and ordered by the job
const char* kindName(Kind);
inline constexpr const char* Gate="gate";      // the asset of a checkpoint in the air (gate.h); `at` is the ground under it
inline unsigned baseOf(const std::string& asset){return asset.size()==5&&asset.rfind("base",0)==0&&asset[4]>='1'&&asset[4]<='4'?unsigned(asset[4]-'0'):0;}   // an area that is a side's base ("base1" to "base4"); 0: it is none
struct Object {
    std::string id;                               // "c1", "a2", "o3", ... ("start", "finish"): a number is never used again in this scene
    Kind kind=Kind::Checkpoint;
    std::string asset;                            // the catalogue's name ("mule", "titan"); "" for the kinds that need none
    std::string name;                             // the player's own name for it, "" none
    Point at;
    float yaw=0;                                  // degrees, 0..360
    int lift=0,tilt=0;                            // scenery, a sign, something to pick up, and a checkpoint that is a gate (asset "gate"): raised by decimetres, tilted by degrees (its front up)
    float radius=0;                               // a zone's or area's size; an enemy group's spread
    unsigned count=1;
    std::string group;                            // objects moved together ("g1"), "" none
    std::string behaviour;                        // an enemy group's: hold, roam, toward
    std::vector<std::array<double,2>> corners;    // an area with corners: x and z from `at`, so that it moves and turns whole
    bool band=false;double low=0,high=0;          // ... and its height band, from `at`
    std::map<std::string,std::string> options;    // only those not at their default
    bool operator==(const Object&) const;
    bool operator!=(const Object& o) const {return !(*this==o);}
};
// One object in an edit. No `before`: it was placed; no `after`: it was deleted.
struct Change { std::string id;std::optional<Object> before,after;size_t index=0; };   // index: its place in the list
struct Edit { std::string what;std::vector<Change> changes; };                         // what: for the player ("Moved 3 things")
constexpr size_t HistoryMax=500;

// The end of every id made here: "" alone; each player who builds along has his own letters (buildmerge.h), so that two never make the same id.
std::string& tail();
class Scene {
public:
    const std::vector<Object>& objects() const {return objects_;}
    const Object* find(const std::string& id) const;
    size_t size() const {return objects_.size();}
    // Another list of objects: nothing to undo, nothing chosen.
    void load(std::vector<Object>);
    uint64_t revision() const {return revision_;}         // a new number after every change (autosave, redraw)
    // ---- Edits. Each is one step of undo; "" or false when there was nothing to do (then no step is made). ------------
    std::string place(Object);                            // its id (the object's own is ignored); the new object is selected
    bool remove(const std::vector<std::string>&);
    bool move(const std::vector<std::string>&,Point by);
    bool moveTo(const std::string& id,Point);
    // Around the middle of what is turned: places and facings together, so a camp turns as one.
    bool turn(const std::vector<std::string>&,float degrees);
    // Copies beside the originals (or by `by`), in a group of their own when the originals were grouped; selected after.
    std::vector<std::string> copy(const std::vector<std::string>&,Point by);
    bool group(const std::vector<std::string>&);bool ungroup(const std::vector<std::string>&);
    // Any other field: `f` changes a copy; id and kind are kept as they are.
    bool change(const std::vector<std::string>&,const std::string& what,const std::function<void(Object&)>& f);
    // Edits made between begin and end are one step (a drag, a prefab): end says what it was.
    void begin();bool end(const std::string& what);void cancel();
    bool canUndo() const {return !undo_.empty()&&!open_;}
    bool canRedo() const {return !redo_.empty()&&!open_;}
    std::string undo();std::string redo();                // what was undone or done again, "" when nothing was
    const std::deque<Edit>& history() const {return undo_;}
    // Another player's edit: applied, not a step of this player's undo.
    void apply(const Edit&);
    // ---- Selection ---------------------------------------------------------------------------------------------------
    const std::vector<std::string>& selected() const {return selected_;}
    void select(const std::vector<std::string>& ids){selected_=known(ids);}
    void select(const std::string& id,bool add=false);    // with its whole group; add: a selected one is taken out again
    void selectNone(){selected_.clear();}
    size_t selectWithin(Point,double metres);             // everything within so many metres on the ground
    // The object the camera points at: along the ray from `from` through `to`, the first whose middle is within
    // `metres` of the ray, or within one part in 25 of its distance (far things are hard to hit). "" none.
    std::string pick(Point from,Point to,double metres=2) const;
    std::string next(const std::string& id,int step=1) const;   // the next in the list, around the end: the controller's way
private:
    std::vector<Object> objects_;std::unordered_map<std::string,size_t> index_;std::vector<std::string> selected_;
    std::deque<Edit> undo_,redo_;std::optional<Edit> open_;uint64_t revision_=0,lastId_=0,lastGroup_=0;
    void commit(Edit);
    void put(const Change&,bool forward);
    void reindex(size_t from=0);
    std::vector<std::string> known(const std::vector<std::string>&) const;   // those that exist, each once
};
// It goes along a route no more, whether it walked it or moved along it: the route is the job's.
inline void noWay(Object& o){for(auto* k:{"move.route","move.mode"})o.options.erase(k);if(o.options.erase("path"))for(auto* k:{"walks","rest","sets out","guides","moves","movepace","movelevel","movetrain","movewith","moverest","moveafter"})o.options.erase(k);}
// How large a piece of scenery is, percent of what it is by itself (option "scale").
inline unsigned sizeOf(const Object& o){const auto i=o.options.find("scale");const int n=i==o.options.end()?100:std::atoi(i->second.c_str());return n>0?unsigned(n):100u;}
float turned(float yaw,float degrees);                    // 0 <= result < 360
}
