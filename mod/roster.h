#pragma once
// The player list and watching another player in group play (config `group_roster`, opt-in; README.md, "The player
// list in group play"). Hold O: the players on this server, near ones first, on the game's common telop (the caption
// F1's page uses, help.h): name, how far and which way (or "another region" when the map says another area), what he
// is doing (down, caught, riding, in a private room, loading); the title holds this game's ping to the server. While
// the list is held, ] and [ pick the next or previous player with a known place to watch: his row is marked, a line
// under the list says where he is ("Watching Bea: 320 m north-east"), his name tag is marked and the HUD gets a marker
// at his place. Esc or letting go of O stops watching. The camera is not moved: the game's camera exports only turn
// the porter's own camera (game_offsets.md, "Watching another player").
//
// Why O and not Tab (the co-op standard's key): the game binds Tab to its cuff links (the map and the main menu), and
// the mod cannot keep a key from the game, so Tab would open the cuff links under the list. O is free in the
// supported build's recorded default bindings and not one of the mod's keys; [ and ] are not bound either.
//
// PgUp/PgDn change eight-row pages; picking a player opens his page. F1 takes priority over this caption.
//
// Pure: no game, no socket. The mod gives the players it knows (the relay's players near, others.h/crowd.h, and the
// server's map list for the far ones, mapicons.h) and the keys; this file decides the rows, the text and the watch.
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::roster {
constexpr unsigned ListKey=0x4f;                 // O (held)
constexpr unsigned PrevKey=0xdb,NextKey=0xdd;    // [ and ] (VK_OEM_4, VK_OEM_6 on a US layout)
constexpr unsigned StopKey=0x1b;                 // Esc: stop watching (the game opens its pause menu as well)
constexpr unsigned PageUpKey=0x21,PageDownKey=0x22; // PgUp/PgDn: free in the recorded default bindings
constexpr size_t MaxRows=32;                     // player rows at most; one more says how many were left out
constexpr size_t PageRows=8;                     // a short caption at 1280x720; PgUp/PgDn reach every row
constexpr size_t NameChars=16;                   // a name is cut to this many characters in a row
constexpr uint64_t RefreshMs=500;                // after a key: a changed list is drawn again at most this often
constexpr uint64_t SettleMs=2000;                // otherwise (distances, ping): at most this often
constexpr uint64_t RetryMs=500;                  // the HUD was not ready: asked again this much later
constexpr double HereMetres=5;                   // nearer than this: "here", no direction
// What a near player is doing, from his presence (core.h flags), the first that applies in this order.
enum class State : uint8_t {Fine=0,Loading,PrivateRoom,Down,Caught,Riding};
const char16_t* stateText(State);                // u"" for Fine
// A player the relay has near (others::Shown): his id, his name, and his presence. at: the core's State axes (x, y up, z).
// icon: his id on the server's map list (hudmarkers::iconId), so that the map's entry for him is not listed twice.
struct Near {
    uint64_t id=0,icon=0;std::string name;bool connected=false,stale=true;uint16_t flags=0;std::array<double,3> at{};
};
// A player on the server's map list (mapicons::Icon), not near: id is the map's icon id. at: game axes (x, y, z up).
struct Far {uint64_t id=0;std::string name;std::array<double,3> at{};uint32_t area=0;};
// This porter: known, where (the core's State axes) and the map's area (0: not known).
struct Here {bool known=false;std::array<double,3> at{};uint32_t area=0;};
struct Row {
    uint64_t key=0;          // near: the player's relay id; far: the map's icon id
    std::string name;bool nearby=false;
    bool placeKnown=false,otherArea=false;double metres=0,east=0,north=0;
    State state=State::Fine;
    std::array<double,3> at{};   // game axes (x, y, z up), for the HUD marker
};
// The rows: near players first (nearest first, those without a place after), then the map's far players not near
// (nearest first, another area after them, then those without a place); never this player (self) or a map entry of a
// player who is near; ties by name, then key. At most MaxRows; `left` (when given) gets how many were cut.
std::vector<Row> rows(const std::vector<Near>&,const std::vector<Far>&,const Here&,uint64_t self,size_t* left=nullptr);
// Is everybody of this name known to be further than `metres` away (another area too)? No when nobody has the name or a place is not known.
bool farAway(const std::vector<Row>&,const std::string& name,double metres);
// "north-east" from metres east and north (+x east, +y north on the map); "" within HereMetres.
const char16_t* direction(double east,double north,bool shortForm=false);
std::u16string distance(double metres);          // "320 m", "2.4 km"
std::u16string wide(const std::string& utf8);    // control characters and invalid bytes dropped
std::u16string rowText(const Row&,bool watched);
std::u16string watchText(const Row&);            // "Watching Bea: 320 m north-east"
std::u16string title(size_t players,int pingMs); // "Players: 5 · ping 34 ms" (ping < 0: not known)
std::u16string body(const std::vector<Row>&,size_t left,uint64_t watching,size_t page=0);
// The next player to watch after `current` (0: none) in the rows' order, forward or back, wrapping; only rows with a
// known place in this porter's area. 0 when there is none.
uint64_t pick(const std::vector<Row>&,uint64_t current,bool forward);
// The HUD marker's id for the watched player: the pings' tag (hudmarkers::ownId), so it is the mod's own and drawn
// with the second set (hudmarkers::attach), and a hash no ping takes (grouppings::markId hashes 12 bytes, this 9).
uint64_t markId(uint64_t key);
// How a watched player is shown beside the list's line: the free camera behind him (spectate.h) when `spectate` is on and
// the game has not kept its own camera over the free one for him; the HUD marker at his place otherwise.
enum class WatchView : uint8_t { Marker, Camera };
WatchView watchView(bool spectateOn,bool cameraGaveUp);
struct Api {
    std::function<bool(const std::u16string& title,const std::u16string& body)> show;   // false: no HUD now
    std::function<void()> hide;
};
// The keys this tick: held (the list key down), and prev, next, stop going down this tick.
struct Keys {bool held=false,prev=false,next=false,stop=false,pageUp=false,pageDown=false;};
struct Counters {uint64_t opens=0,draws=0,picks=0,stops=0;};
class List {
public:
    List(Api api,std::function<void(const std::string&)> log):api_(std::move(api)),log_(std::move(log)) {}
    // One game-thread tick. allowed: the player is in the world and no game event runs. pingMs: this game's round trip
    // to the server (< 0: not known).
    void tick(const Keys&,bool allowed,const std::vector<Row>&,size_t left,int pingMs,uint64_t now);
    void close();                            // hidden now, and nobody watched
    bool shown() const {return shown_;}
    uint64_t watching() const {return watching_;}
    size_t page() const {return page_;}
    const std::optional<Row>& watched() const {return watched_;}   // the watched player's row as of the last tick
    const std::u16string& lastTitle() const {return title_;}
    const std::u16string& lastBody() const {return body_;}
    const Counters& counters() const {return counters_;}
private:
    void stopWatching(const char* why);
    Api api_;std::function<void(const std::string&)> log_;
    bool shown_=false,keyed_=false;uint64_t retryAt_=0,drawnAt_=0,watching_=0;std::optional<Row> watched_;
    size_t page_=0;
    std::u16string title_,body_;Counters counters_;
};
}
