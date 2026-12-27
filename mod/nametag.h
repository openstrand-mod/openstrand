#pragma once
// A name over a player (game_offsets.md "Finding the marker HUD and a custom label"): one of the game's hologram-name
// records (the labels the game shows over porters' holograms) with the partner's name, kept at a point above the
// partner body. The game's own HUD projects and draws the nearest few records; the mod only registers its record, moves
// its point every tick and unregisters it. The record and its memory are the mod's.
#include "discovery.h"
#include "colours.h"
#include "../core/core.h"
#include <optional>
#include <vector>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
namespace mod::nametag {
constexpr uint64_t EmptyText=0x4f6cf10;   // the game's shared empty string (a tag constructor's first load)
struct Api {
    std::function<uint64_t(const std::u16string& name,const std::array<double,3>& at)> create;   // a registered record, or 0
    std::function<void(uint64_t record,const std::array<double,3>& at)> move;
    std::function<void(uint64_t record)> remove;    // unregistered and freed (only from a list still current)
    std::function<void(uint64_t,uint32_t)> tint;   // optional RGB adapter; 0 restores the native style
};
class Tag {
public:
    static constexpr unsigned MaxFailures=3;static constexpr size_t MaxName=24;   // refusals in a row before it stops asking (until it is not wanted for a tick, or RetryMs)
    static constexpr uint64_t RetryMs=5000;   // after MaxFailures it asks again this long later (with a clock given), one try each time
    Tag(Api api,std::function<void(const std::string&)> log):api_(std::move(api)),log_(std::move(log)){}
    // permitted=false or no point: the label goes (and earlier refusals are forgotten). A new name replaces it.
    // nowMs: the caller's clock (0: none given, so no timed retry). The HUD's record list can be missing for a while with a label still wanted
    // (a pause menu, a load): giving up for good then left a player nameless until his body hid.
    void tick(bool permitted,const std::u16string& name,const std::array<double,3>* at,uint32_t colour=0,uint64_t nowMs=0);
    void forget(const char* why);   // the world was replaced: the record goes back to remove(), which checks its list
    uint64_t record() const {return record_;}
private:
    Api api_;std::function<void(const std::string&)> log_;uint64_t record_=0;std::u16string name_;unsigned failures_=0;uint64_t gaveUpAt_=0;
};
// Several labels, one per body, by key (the mod uses 0 for the partner and a player's id for another player). They share
// one Api: each label is a record of its own, made after its body is there, moved with it every tick, removed when the
// body hides or its key is no longer listed. The game's HUD presents three hologram names at a time, the nearest by
// its own sort, and how many records its list takes has only been seen with one of the mod's: so the set registers at
// most `limit` records at once (LabelsAtOnce by default), key 0 first, then the bodies nearest the viewer, then the
// labels without a body (cases on the ground, far players) nearest the viewer. A label that has its record keeps it until
// another of its kind is KeepMetres nearer, so two at about the same distance do not swap every tick. LabelsAtOnce is the
// HUD's own count (it presents the nearest three records, game_offsets.md "Finding the marker HUD and a custom label"):
// with more of the mod's own records the HUD would pick the nearest three itself, and a case lying nearer than a player
// would hide his name. limit 0 registers one for every shown body (not run live).
constexpr size_t LabelsAtOnce=3;constexpr double KeepMetres=2;
constexpr double BodilessAfter=1e12;   // added to a body-less label's distance in the choice: after every body
// Where a body's label goes (above its head); nothing while the body is hidden, gone or unreadable.
using Where=std::function<std::optional<std::array<double,3>>(uint64_t body)>;
// at: where the label goes for one without a body (a player not drawn here, at his place on the map); a body's label
// always goes where its body is.
struct Named {uint64_t key=0,body=0;std::u16string name;std::optional<std::array<double,3>> at;uint32_t colour=0;};
// Bodies nearer to each other than SameSpotMetres (sideways) have their names one above the other: StackMetres apart, and StackPerMetre more
// for every metre to the viewer.
constexpr double SameSpotMetres=0.8,StackMetres=0.16,StackPerMetre=0.035;
void stack(const std::vector<Named>&,std::vector<std::optional<std::array<double,3>>>& at,const std::array<double,3>* viewer);
// The game's own list of orders (top left, a few seconds after one is taken or a goal is reached) covers this part of the picture; a name whose
// middle lies here would stand on its lines, so it waits until the list has gone. x and y: 0..1 of the picture, metres: how far before the camera.
constexpr double ListRight=0.60,ListTop=0.03,ListBottom=0.34;
bool overList(double x,double y,double metres);
class Tags {
public:
    Tags(Api api,Where where,std::function<void(const std::string&)> log,size_t limit=LabelsAtOnce):api_(std::move(api)),where_(std::move(where)),log_(std::move(log)),limit_(limit){}
    // One game-thread tick with everybody who should have a label now. permitted=false (a game event, the setting
    // off): every label goes. viewer: where this porter is (the labels' axes), for the choice of the nearest; without
    // it the order listed decides. Log lines of key 0 read "TAG ..", of any other key "TAG player <key> ..".
    void tick(bool permitted,const std::vector<Named>&,const std::array<double,3>* viewer=nullptr,uint64_t nowMs=0);
    void limit(size_t most){limit_=most;}   // the most records at once; 0: no limit
    void forget(const char* why);   // the world was replaced: every record goes back to remove(), which checks its list
    size_t size() const {return tags_.size();}
    size_t shown() const;           // labels that exist in the game now
    uint64_t record(uint64_t key) const {auto it=tags_.find(key);return it==tags_.end()?0:it->second->record();}
private:
    Api api_;Where where_;std::function<void(const std::string&)> log_;size_t limit_;std::map<uint64_t,std::unique_ptr<Tag>> tags_;
};
std::u16string fromUtf8(const std::string&);   // printable characters only, at most Tag::MaxName; invalid bytes dropped
// A name on the wire as CARGO events of type 10: up to MaxBytes of UTF-8 in chunks of 9 bytes (item: 4 bytes; ref: chunk
// index (4 bits), chunk total (4 bits), 5 bytes: 48 bits); the core delivers them in order, exactly once.
constexpr uint8_t WireType=10;constexpr size_t MaxBytes=36;
std::vector<ds::CargoEvent> encode(const std::string& utf8);   // cut at MaxBytes on a character boundary
class Receiver {
public:
    std::optional<std::string> feed(const ds::CargoEvent&);   // the partner's whole name when its last chunk arrives
private:
    std::string pending_;unsigned next_=0,total_=0;
};
// The hologram-name record list (the UI hub's +0xf0) as the game's record constructor and destructor use it (0x307e170,
// 0x3081db0): an SRW lock at +0x20, the next record id at +0x28, an Array of record pointers {count i32, capacity i32,
// data} at +0x30; a record's text (the game's string) at +0x10, its id at +0x1c. The Xbox app's build has neither
// function (both are inlined into their one caller, the destructor with the game's free of the record), so the mod
// registers and unregisters its own record itself, on every build, as they do.
namespace records {
constexpr size_t Lock=0x20,NextId=0x28,Array=0x30,Data=0x38,Text=0x10,Id=0x1c,Size=0x30;
struct Ops {
    std::function<void(uint8_t* lock)> lock,unlock;
    std::function<void(uint8_t* array,uint8_t* record)> append;   // the game's Array append (0x1904030)
};
// Under the list's lock: the record takes the next id and is appended.
void join(uint8_t* list,uint8_t* record,const Ops&);
// Under the list's lock: every entry with the record's id removed, the last first, the others kept in order (the array
// keeps its memory, as the game's remove does when asked to). Returns how many went.
size_t leave(uint8_t* list,const uint8_t* record,const Ops&);
}
Api nativeApi(discovery::Sampler&);
}
