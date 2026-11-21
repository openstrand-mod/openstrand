#pragma once
// Map markers shared in group play (config `group_markers`, opt-in; README "Map markers shared"). The pins a player puts
// on his game's map (the game's user markers: five groups of ten points, a group one pin or a route; marker.h) appear on
// the other players' maps, under his name, and go when he removes them.
//
//   His own:   the mod reads the game's 50 user-marker records (read only, never written), about once a second, and says
//              the whole set to the server (POST .../coop/pins with the notice token; ../world/README.md "Map markers
//              shared") when it changes, at most once a second, and again every RefreshMs so the server keeps it. The
//              partner path's own markers (marker.h, fingerprinted) are never said. A read that is not the whole block
//              (a menu, a load) says nothing: the server keeps the last set until it hears again or the game falls silent.
//   The others': read every few seconds from the same route, nearest players first, only the map on show; drawn as
//              icons in the map menu's own list (mapicons.h: a second set beside the other players, with the map's
//              "Custom Marker" kind), labelled "<name>'s marker". Nothing is made in the game: no user marker, no save
//              record, nothing reached or removed by walking up to it. The others' pins are never the player's own.
//
// The game keeps no map (area) with a user marker (its set routine drops the area it is handed; game_offsets.md, "Map
// markers"), so a pin is tagged with the map this porter is in when the mod first sees it, and keeps that tag.
#include "mapicons.h"
#include "marker.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
namespace mod::groupmarkers {
constexpr uint64_t LookMs=1000;                    // how often the game's user markers are read
constexpr uint64_t GapMs=1000,RefreshMs=20000;     // a changed set at most once a second; the same set every 20 s (the server forgets one silent for 60 s)
constexpr uint64_t ReadMs=3000,FailMs=10000,MaxWaitMs=30000;
constexpr uint8_t DefaultKind=0xae;                // the map's "Custom Marker" (seen live 2026-11-19); its lookups of a real marker by id are null-checked
constexpr size_t NameUnits=15;                     // of the name before "'s marker" (the map's label holds mapicons::NameChars)
constexpr double Range=100000;                     // metres on every axis, as the server takes them
struct Pin { float x=0,y=0,z=0;uint32_t area=0;uint8_t group=0,point=0;
    bool operator==(const Pin& o) const {return x==o.x&&y==o.y&&z==o.z&&area==o.area&&group==o.group&&point==o.point;}
    bool operator!=(const Pin& o) const {return !(*this==o);} };
// This player's pins in the game's records: in use, not the mod's own (marker::stamped), a group and point the game has,
// finite and inside Range; in group and point order. A pin seen before keeps the map it was first seen in; a new one
// gets areaNow (0: not known). nullopt: the records are not the whole block (nothing is known now).
class Own {
public:
    std::optional<std::vector<Pin>> update(const std::vector<marker::Record>&,uint32_t areaNow);
private:
    std::vector<Pin> last_;
};
std::string body(const std::vector<Pin>&);   // {"pins":[{"x","y","z","area","group","point"},...]}
// When to say the set: the first time, then a changed set GapMs after the last saying at the soonest, the same set again
// RefreshMs after it. The body to post, or nothing now.
class Outbox {
public:
    std::optional<std::string> due(const std::vector<Pin>&,uint64_t now);
private:
    bool said_=false;std::vector<Pin> last_;uint64_t at_=0;
};
struct Player { std::string id,name;std::vector<Pin> pins; };
struct Answer { bool read=false,on=false;uint64_t waitMs=0;std::vector<Player> players; };
Answer parse(const std::string& body);   // never throws; pins in the wrong form are left out
// The label of a player's pins on the map: "Ann's marker" (the name cut to NameUnits, control characters dropped; "A
// player's marker" without one).
std::u16string label(const std::string& name);
// A pin's icon id: stable for (player, group, point), tagged 0x4d4d (the map's label hook takes ids with top byte 0x4d;
// the other players' icons are 0x4d50..., the lab's test ring 0x4d51...), never a real marker's id.
uint64_t iconId(const std::string& player,uint8_t group,uint8_t point);
std::vector<mapicons::Icon> icons(const Answer&);   // at most mapicons::MaxIcons
struct Result { int status=0;std::string body; };
// The talk with the server, on a thread of its own (never the game's): the latest set offered is posted (a newer one
// replaces one not posted yet; a failed one is tried again after FailMs), and the others' pins are read every ReadMs
// (or the longer wait the server asks, at most MaxWaitMs) and published to `board` (empty while the server says off,
// and after two failed reads in a row).
class Link {
public:
    using Get=std::function<Result()>;using Post=std::function<Result(const std::string&)>;
    Link(Get get,Post post,mapicons::Board& board,uint64_t readMs=ReadMs,uint64_t failMs=FailMs);   // the times: for tests
    ~Link();
    void offer(std::string body);
    struct Counters { unsigned reads=0,posts=0,refused=0,shown=0,players=0;bool on=false;int lastStatus=0; };
    Counters counters() const;
private:
    void run();
    Get get_;Post post_;mapicons::Board& board_;uint64_t readMs_,failMs_;mutable std::mutex lock_;std::condition_variable wake_;bool stop_=false;
    std::optional<std::string> pending_;Counters counters_;std::thread thread_;
};
}
