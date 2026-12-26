#pragma once
// Vehicles left for the others in group play (opt-in `parked_vehicles`; the server's rule `cargo`; ../world/README.md,
// "Vehicles left for the others"). As in the game's own online play, a truck or bike another player left behind stands
// in this world as a real vehicle of the game, and whoever gets in first has it:
//
// - This porter gets out of a vehicle and stays out ParkAfterMs: it is told to `…/coop/vehicles` (op park: kind, look,
//   place, rotation, area, his relay id) and the server's id comes back. When he gets into it again, op back: it goes
//   from the others' worlds. His own vehicle stays in his world as it is; nothing changes there.
// - The others' vehicles the server lists are made here near the porter with the game's own request for an online
//   vehicle (game_offsets.md, "Vehicles left by other players"): a whole vehicle of the game, physics, driving and all,
//   but with no cargo (the request carries none), marked as an online vehicle, so the game keeps it out of the save
//   as it keeps its online vehicles out (unless the player used it or stands near it when the game saves, as the game
//   does for online vehicles). The copy carries the server's id, so this plan finds it again among the game's vehicles.
// - When this porter gets into such a copy, op take: the first take wins and the server lists it as gone to everyone
//   else; the copy is his from then on (left again, it is parked as his). A copy whose vehicle the server lists as gone
//   (taken by someone else, driven back by its owner, a week old) is removed here, unless this porter sits in it or
//   has driven it. A copy the save kept from an earlier session is found again by its id: still listed, it is this
//   plan's again; no longer listed and never driven here, it goes.
// - While a copy stands here, the owner's display vehicle (othervehicles.h, parked where he got off) is hidden: the
//   real one takes its place.
//
// Game-free here: the answer, the message bodies, the plan, the courier with a stand-in for HTTP.
#include "codepins.h"
#include "vehicleextra.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>
namespace mod::parked {
constexpr uint64_t ParkAfterMs=3000;          // out of his vehicle this long: it is left for the others
constexpr double NearMetres=800,FarMetres=1200;   // others' vehicles are made within NearMetres; a copy beyond FarMetres goes
constexpr unsigned MaxCopies=8,TriesPerVehicle=3,MakesPerStep=1;
constexpr uint64_t AppearMs=6000;             // a copy asked for that the game has not made by then is asked again
constexpr size_t MaxOwn=8;                    // vehicles of this porter the plan follows
constexpr uint64_t WaitMinMs=1000,WaitMaxMs=60000,FailWaitMs=10000;
struct Look { uint8_t variant=0; uint16_t paint=0; };
struct Place { std::array<double,3> position{}; std::array<float,9> rotation{1,0,0,0,1,0,0,0,1}; };   // game axes, row-major
// How a thing stands that faces `yaw` (degrees, 0 north, 90 east) on ground that rises `ahead` along its way and `right` across it (metres a metre): rows right, forward, up.
std::array<float,9> standing(double yaw,double ahead=0,double right=0);
// A vehicle on the server: kind 1 bike, 2 truck (ds::VehicleKind); owner: the relay id its owner's mod gave.
struct Vehicle { std::string id; uint8_t kind=0; Look look; Place at; int64_t area=0; uint64_t owner=0; };
struct Answer { bool read=false,full=false,on=true,more=false; std::string version; uint64_t waitMs=3000;
                std::vector<Vehicle> vehicles; std::vector<std::string> removed; };
Answer parse(const std::string& body);
uint64_t delayAfter(const Answer&,unsigned& failures);
enum class Op { Park, Take, Back };
struct Say { Op op=Op::Park; uint64_t local=0; std::string id; uint8_t kind=0; Look look; Place at; int64_t area=0; uint64_t owner=0; };
std::string body(const Say&);   // the JSON the server takes
// A copy as the game holds it (any online vehicle with an id this server gave, made in this session or kept by the
// save from an earlier one): its actor, its entity (0 while the game has not made one, far away), and whether this
// porter has driven it (the game's "used" bit, actor +0x198 bit 31: the game then keeps it, and so does this plan).
// atKnown/at: the entity's place, read only when the entity's own GameActor id (+0x314) names this actor (a reused
// pointer or another class leaves it unknown); the decision below uses it only when known.
struct Copy {
    uint64_t actor=0,entity=0;bool used=false;bool atKnown=false;Place at;
    // The actor's cargo-carrier record at +0x140: bounded read by vehicleextra::readCarrierState when the game's
    // vehicle API made this copy. carrierKnown false: the record was not read or did not validate (unknown);
    // carrierPositive is the exact 0x2f70020 test, the 32-bit field at +0xc compared as f32 > 0.0.
    bool carrierKnown=false,carrierPositive=false;
    Copy()=default;
    Copy(uint64_t a,uint64_t e,bool u=false):actor(a),entity(e),used(u){}
};
// The game's save keeps an online (unowned) vehicle when this porter drove it (used), when the carrier record at
// actor+0x140 has its +0xc field > 0.0f, or when its 3D squared distance to the porter is strictly below 22500
// (= 150 m) at 0x2f70020. Nothing here is written. False means the game drops it by all known checks; nullopt means
// the outcome is unknown: a far place that was not validated, or a far place with an unreadable carrier record.
std::optional<bool> saveKeeps(const Copy&,const std::array<double,3>& porter);
// Valid 21-bit GameActor id (1..NoActor-1; 0 unset, NoActor sentinel, and values above 21 bits are refused).
bool validActorId(uint32_t id);
}
namespace mod::discovery { class Sampler; }
namespace mod::parked {
// Read `entity`'s finite position only when `actor`'s GameActor::Id (+0x8) and `entity`'s Entity::ActorId (+0x314) are
// both readable, valid, non-sentinel, and equal. Leaves `out` unchanged and returns false on any failure.
bool readCopyPlace(const discovery::Sampler&,uint64_t actor,uint64_t entity,Place& out);
// What the game shows this step.
struct Seen {
    bool porterKnown=false; std::array<double,3> porter{};   // game axes
    bool rideKnown=false;   // whether `riding` was read this step; false: no conclusion about riding
    uint64_t riding=0;      // the vehicle entity this porter sits in, 0 on foot
    uint8_t kind=0; Look look;   // that vehicle's
    std::map<uint64_t,Place> own;              // where each vehicle of wanted() stands now; absent: gone from this world
    std::map<std::string,Copy> copies;         // every copy the game holds now, by id
    int64_t area=0; uint64_t me=0;             // the game's area; this player's relay id
};
// Whether a copy's id is one the server gave ("y" and letters and digits, world/collections.cpp freshId). What a game makes for
// itself carries a hyphen: "ydebug-" (asked for by hand), "ydrive-" (the follower of somebody who drives), "yjob-" (a job's).
bool fromServer(const std::string& id);
// What is not the server's business leaves the picture: this game's own copies, which the server cannot know and the plan would
// take away as "no longer listed", and the ride itself while it is a job's vehicle, so that one left somewhere is not offered to
// everybody and never outlives its job.
void onlyShared(Seen&);
// A job's vehicles that no run of now has made: the game's save keeps one that was driven or stood within 150 m of the porter (saveKeeps),
// and it comes back with a later load, when its job is long over. The ids to take away, never the one he sits in.
std::vector<std::string> leftOver(const std::map<std::string,Copy>& copies,const std::set<std::string>& mine,uint64_t riding);
struct Step {
    std::vector<Say> say;                      // for the server, in order
    std::vector<Vehicle> make;                 // others' vehicles to ask the game for
    std::vector<std::string> remove;           // copies to take out of the game (their ids)
    std::vector<uint64_t> hide;                // owners whose display vehicle the copy replaces
    std::vector<std::string> notes;            // log lines
};
class Plan {
public:
    Step step(const Seen&,uint64_t now);
    // The server answered a park: its id, or "" when refused (the vehicle then stays this porter's alone until he
    // rides it again).
    std::vector<Say> answered(uint64_t local,const std::string& id);
    void take(const Answer&);
    std::vector<uint64_t> wanted() const;      // own vehicles whose place the next step needs
    void forget();                             // the world was replaced: own vehicles and copies went with it
    // The copies this plan made for `owner`'s listed vehicle (owner: the relay id the server gives). Observation only:
    // the prompt diagnostic compares an actor-backed copy with a display vehicle; it makes, moves and removes nothing.
    struct OwnedCopy { std::string id; uint8_t kind=0; };
    std::vector<OwnedCopy> copiesOf(uint64_t owner) const;
    size_t listed() const {return listed_.size();}
    size_t copies() const {size_t n=0;for(auto& m:made_)if(m.second.actor)++n;return n;}
    size_t parkedHere() const {size_t n=0;for(auto& o:own_)if(!o.second.id.empty())++n;return n;}
private:
    struct Own { uint8_t kind=0; Look look; uint64_t outSince=0,since=0; std::string id; bool inFlight=false,refused=false,backWhenAnswered=false; };
    struct Made { uint64_t askedAt=0; unsigned tries=0; uint64_t actor=0,entity=0; };
    std::map<uint64_t,Own> own_;uint64_t riding_=0;
    std::map<std::string,Vehicle> listed_;std::map<std::string,Made> made_;
    std::set<std::string> givenUp_,takenHere_;bool fullRead_=false;   // fullRead_: listed_ is the server's whole list
    std::set<std::string> persistNoted_;   // the save-persistence decision was said once for this copy (cleared with the world)
};
// The one thread that talks to the server: messages in order, then reads (since the last version) at the server's pace.
struct Result { int status=0; std::string body; };
class Courier {
public:
    using Get=std::function<Result(const std::string& since)>;
    using Post=std::function<Result(const std::string& body)>;
    Courier(Get,Post,std::function<void(const std::string&)> log);
    ~Courier();
    void send(std::vector<Say>);
    struct Answered { uint64_t local=0; std::string id; };
    std::vector<Answered> answered();
    std::vector<Answer> reads();
    uint64_t sent() const {return sent_.load(std::memory_order_relaxed);}
    uint64_t lost() const {return lost_.load(std::memory_order_relaxed);}   // takes and backs answered 409 (someone was first)
private:
    void run();
    Get get_;Post post_;std::function<void(const std::string&)> log_;
    std::deque<Say> out_;std::vector<Answered> answered_;std::vector<Answer> reads_;
    std::atomic<uint64_t> sent_{0},lost_{0};std::mutex lock_;std::condition_variable wake_;bool stop_=false;std::thread thread_;
};
// The game's side (Windows, pinned build; signature-checked, throws when the image differs).
struct Where { uint8_t kind=0; Look look; Place at; };
// The follower's real vehicle for a player (vehicle_drive_apply's "ydrive-<player>", drivenative.h), from the game's
// copies, when it has a live actor and entity. Read-only: nothing is made, registered or removed.
std::optional<Copy> followerCopy(const std::map<std::string,Copy>& copies,uint64_t player);
// Every live actor of a kind's vehicle unit, whatever its source bits or id: what the debug spawner watches for its
// new vehicle (live gn192: the trucks and bikes it asked for stood at the asked spot, the unit's live count one higher,
// and `copies` did not name them). flags and id are logged so the id route can be checked.
// lod: the actor's u32 +0x24 (2: it has an entity, the actor manager's readers).
struct UnitActor { uint64_t actor=0,entity=0; std::array<double,3> at{}; uint32_t flags=0,lod=0; std::string id;
    bool readable=true;uint64_t reference=0;   // false: LOD/flags/reference unreadable, never assume zero
    bool live=false; std::optional<bool> releasePending; vehicleextra::CarrierState carrier; };  // live +0x20; +0x19e bit 3; +0x140
// The exact save-filter inputs of one vehicle actor (0x2f70020). Read-only and bounded: the carrier record is the
// same bounded read the parked copies use. `keep` is Unknown when the outcome cannot be decided (an online vehicle
// that is not driven, with an unreadable carrier record, not within the distance rule).
struct PersistRow {
    uint8_t kind=0; UnitActor actor; vehicleextra::CarrierState carrier;
    bool live=false,releasePending=false,distanceKnown=false;
    float squaredDistanceM2=0.0f;
    vehicleextra::PersistKeep keep=vehicleextra::PersistKeep::Unknown;
};
PersistRow persistRow(uint8_t kind,const UnitActor&,bool porterKnown,const std::array<double,3>& porter);
std::vector<PersistRow> persistCensus(const std::vector<UnitActor>&,uint8_t kind,bool porterKnown,
                                      const std::array<double,3>& porter);
// The vehicle a request made: an actor not in the unit before the request, within ArrivalMetres of the asked spot
// (the nearest of them), with an entity unless body is false. Live gn192/gn194: the request's actor stood at the asked
// spot (the unit one actor more) but no entity came within 10 s and nothing was drawn there; with body false the
// observer names that actor in its timeout line.
constexpr double ArrivalMetres=3;
std::optional<UnitActor> arrival(const std::vector<UnitActor>& now,const std::set<uint64_t>& before,const std::array<double,3>& asked,bool body=true);
struct Api {
    std::function<std::string(const Vehicle&,const UnitActor&,const std::function<void(const std::string&)>&)> promote; // experimental; Probe gates it
    std::function<std::vector<UnitActor>(uint8_t kind)> unitActors;                 // 1 bike, 2 truck
    std::function<bool(const Vehicle&)> spawn;                                        // the game's online-vehicle request
    std::function<std::map<std::string,Copy>()> copies;                              // the copies the game holds, by id
    std::function<bool(const std::string& id)> remove;                                // release the copy's actor
    std::function<std::optional<Where>(uint64_t entity)> where;                       // a truck or bike entity: kind, look, place
};
}
namespace mod::discovery { class Sampler; }
namespace mod::parked {
Api nativeApi(discovery::Sampler&);
// The game code the vehicle requests call: the unit's request queue and its unit-kind call, the actor release and the two engine
// string functions, by the pinned build's bytes and the Xbox app's own (the same functions, other frames).
const codepins::Table& requestCode();
std::string verifyRequestCode(const discovery::Sampler&);   // "" when every one is as pinned for the running build
}
