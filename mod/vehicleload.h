#pragma once
// Cargo loaded onto another player's truck, bike or floating carrier in group play (config `group_load`, opt-in, with
// group_handover and others_vehicles or others_carts; README "Loading cargo onto another player's vehicle"). Standing
// next to another player's vehicle as this game shows it, the hand-over key (H) offers one of this porter's cases to be
// loaded onto it. It is a hand-over with a destination (../world/handover.h `dest`): the server decides each step with
// the same states and timeouts, so the case leaves the giver's load once and is made in the owner's game once:
//
//   giver: offer (dest, to the owner) -> (the owner's game accepts) -> DeleteBaggage on its record -> released
//   owner: accept, by his game, no key (his vehicle of that kind near the offer, and its carrier) -> (released) ->
//          CreateBaggage where the giver stood, beside the vehicle -> received -> the game's load request puts that
//          record on the vehicle's carrier, when the game's own test says it fits -> the record read back: on it or not
//
// The case is made on the ground first and only then loaded (game_offsets.md, "Loading another player's vehicle": a
// kind-1 request on the cargo manager's queue with the record's index, the carrier's id and a slot type of that
// carrier). A load the game refuses, one that does not fit, a carrier this game cannot find, or a load that does not
// show on the record leaves the case beside the vehicle: never lost, never twice. Hand-over lesson (live 2026-11-21:
// the game's give made the item off the porter): nothing is counted loaded until the record says it is on that carrier.
//
// Game-free here: which vehicle the porter is next to, the owner's carriers, the request's bytes, the record reads, and
// the Desk that turns the server's answers into what each game must do. mod.cpp runs it on the game thread beside the
// hand-over's Desk, through the hand-over's courier (the answers are told apart by `dest`).
#include "handover.h"
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::vehicleload {
enum class Dest:uint8_t{Vehicle,Cart};
const char* destName(Dest);                       // "vehicle", "cart": the wire's dest
std::optional<Dest> destOf(const std::string&);
// --- Which vehicle the giver stands next to. kind: the wire's vehicle kind (ds::Motorbike 1, ds::Truck 2, ds::Car 3)
// or CartKind; at and rotation: its transform as shown here (game axes; rotation rows right, forward, up).
constexpr uint8_t CartKind=9;
inline Dest destFor(uint8_t kind){return kind==CartKind?Dest::Cart:Dest::Vehicle;}
struct Target { uint64_t owner=0; uint8_t kind=0; std::array<double,3> at{}; std::array<float,9> rotation{1,0,0,0,1,0,0,0,1}; std::string name; };
// Within ReachMetres of the vehicle's outline on the ground (inside counts) and HeightMetres of its height.
constexpr double ReachMetres=1.5,HeightMetres=2.5;
struct Outline { double halfRight=0,halfForward=0; };
Outline outline(uint8_t kind);
double gap(const std::array<double,3>& here,const Target&);   // metres from the outline (0 inside); infinite off height
std::optional<Target> aim(const std::array<double,3>& here,const std::vector<Target>&);   // the nearest within reach
std::u16string what(uint8_t kind);                // "truck", "bike", "vehicle", "floating carrier"
std::u16string whatOf(Dest);                      // the owner's side: "vehicle", "floating carrier"
// --- The owner's carriers (cargo manager *(base+Manager): +CarrierCount count, +CarrierArray array). type:
// EDSBaggage2CarrierType (2 cart, 3 truck, 4 bike); slot: the first slot type the carrier has that is not a passenger
// seat; entity: the carrier's +0x20 less 0x20 (as for carts, carts.h; assumed for trucks and bikes), placed when that
// entity's +0xc8 is a sane world position.
constexpr uint32_t CartCarrier=2,TruckCarrier=3,BikeCarrier=4;
constexpr uint8_t PassengerSeat=69;
// A truck's or bike's cargo bed is slot type 0 (Default; live 2026-11-22 a truck's carrier had slots 0 and 69), so
// "no cargo slot" is NoSlot, never 0.
constexpr uint8_t NoSlot=0xff;
struct Carrier { uint64_t address=0,entity=0; uint32_t id=0,type=0; uint8_t slot=NoSlot; bool placed=false; std::array<double,3> at{}; std::vector<uint8_t> slots; };
constexpr double OwnReachMetres=15;               // the server's LoadReachMetres
// The owner's carrier a load goes onto: one of the destination's types, placed, nearest the offer's place within
// OwnReachMetres, never one this game draws for another player (`shownIds` carrier ids, `shownEntities` entities).
std::optional<Carrier> own(Dest,const std::array<double,3>& place,const std::vector<Carrier>&,const std::set<uint32_t>& shownIds={},
                           const std::set<uint64_t>& shownEntities={});
constexpr uint64_t Queue=0x46d9f0;
// The carrier of a vehicle this porter rides (live 2026-11-22: `own` found none for the truck he sat in, its carrier
// not placed where it looks): the vehicle entity's own DSBaggage2CarrierComponents (+0x90 count, +0x98 array, vtable
// DSBaggage2CarrierComponent::Vtable) hold it at +0x50, the carrier the porter's cargo logic near a vehicle reads (ride.cpp). It counts
// only when the manager lists it (the game's load finds a carrier there by id), as a truck or bike with a slot.
constexpr unsigned MaxComponents=256;
std::vector<uint64_t> entityCarriers(const discovery::Sampler&,uint64_t entity);   // each carrier component's +0x50
std::optional<Carrier> ridden(Dest,const std::vector<uint64_t>& addresses,const std::vector<Carrier>&);
std::string describe(const std::vector<Carrier>&,const std::vector<uint64_t>& ridden);   // the log line when none is found
constexpr uint64_t CarrierType=0,CarrierSlotCount=0x10,CarrierSlots=0x18,CarrierEntity=0x20,CarrierId=0x38,SlotType=1;
constexpr unsigned MaxCarriers=4096,MaxSlots=64,MaxRecords=0x1fff;   // an index mask (recordAddress), not the record count
std::vector<Carrier> readCarriers(const discovery::Sampler&,mod::ImageBase base);
inline uint64_t recordAddress(uint64_t manager,uint32_t index){return manager+game::DSBaggage2Manager::Records+uint64_t(index&MaxRecords)*game::DSBaggage2Manager::RecordStride;}
uint64_t slotOf(const discovery::Sampler&,const Carrier&,uint8_t type);   // the carrier's slot of that type, 0: none
// The porter's own back: his carrier component's carrier (its id is 0, live 2026-12-08) and its slot 1; nullopt: not readable.
constexpr uint8_t BackSlot=1;struct Back { uint64_t slot=0;uint32_t carrier=0; };
std::optional<Back> back(const discovery::Sampler&,uint64_t porter);
// The id of the carrier the record at `index` is held by (+0x80 holder type set, +0x90 slot, slot +0x28 carrier, +0x38
// id); none when it is on none (in the world) or the chain does not read.
std::optional<uint32_t> holder(const discovery::Sampler&,uint64_t manager,uint32_t index);
// --- The load request (kind 1, 0x90 bytes, as AddBaggageToPlayer builds it but with a carrier id and a record index):
// +0 kind 1, +4 0xffffffff (no item hash: the index), +8 the record index, +0xc the carrier id, +0x10 the slot type,
// +0x11 GUID 0, +0x28 3 f64 0, +0x40 9 f32 identity, +0x80 flags 0 (never repack the slot: no case of the owner's moves).
using Request=std::array<uint8_t,0x90>;
Request request(uint32_t index,uint32_t carrier,uint8_t slot);
// The game's own calls, checked by their bytes at the pinned addresses first (nativeLoad throws when they differ): fits
// is the queue's own test 0x2cd22c0(record, slot) under the manager's lock (0x7bf49e8, its enter 0x1a03f20 and leave
// 0x1943a30); queue appends a request with 0x2c2a9c0(manager + Queue, &request). Game thread only.
struct Native { std::function<bool(uint64_t record,uint64_t slot)> fits; std::function<void(const Request&)> queue; };
#ifdef _WIN32
Native nativeLoad(discovery::Sampler&);
#endif
// The calls above, checked by their first bytes (codepins.h), with the Xbox app's build's own bytes where they differ.
constexpr uint64_t QueueAppend=0x2c2a9c0,SlotFits=0x2cd22c0,CargoLock=0x7bf49e8;
codepins::Table loadPins();
// The cargo manager's lock (an SRW lock at CargoLock): the pinned build calls it through two thunks (enter 0x1a03f20,
// leave 0x1943a30: jmp [AcquireSRWLockExclusive] / jmp [ReleaseSRWLockExclusive]); the Xbox app's build has no enter thunk
// and calls the kernel through its import slots (the places of the pinned slots 0x3b3a528 / 0x3b3a538) at each use.
// thunks: call these RVAs (checked by their bytes); else read the call's target from these import slots.
struct LockCalls { uint64_t enter=0,leave=0; bool thunks=true; };
LockCalls lockCalls(const std::string& build);
codepins::Table lockThunkPins();
#ifdef _WIN32
// The lock's two calls for the running build, or why not (thunk bytes differ; an import slot is not the kernel's call).
struct CargoLockFns { void(*enter)(uint64_t)=nullptr; void(*leave)(uint64_t)=nullptr; std::string why; };
CargoLockFns cargoLock(const discovery::Sampler&);
#endif
// --- What the game must do (game thread).
struct Act { enum Kind:uint8_t{Remove,Drop,Make,Load} kind=Remove; uint32_t hash=0,index=0,carrier=0; uint8_t slot=0; std::array<double,3> at{}; std::string id; };
// Remove: DeleteBaggage(index), the giver's case. Drop: CreateBaggage(hash) at the giver's feet (his release came too
// late after the removal). Make: CreateBaggage(hash) at `at`, in the owner's game. Load: the request above, when fits.
struct Step { std::vector<handover::Say> say; std::vector<Act> act; std::vector<std::u16string> lines; std::vector<std::string> log; };
struct Own { std::array<double,3> at{}; uint32_t carrier=0; uint8_t slot=NoSlot; };   // the owner's vehicle: where, its carrier (0: none known)
constexpr uint64_t RemoveWaitMs=5000,MakeWaitMs=8000,LoadWaitMs=4000,FindAgainMs=1000,AskAgainMs=3000;
class Desk {
public:
    // find: this porter's own vehicle of a kind near a place (none: not found; his own place is said then, and the case
    // is made beside where the giver stood). loadedOn: the carrier id a record is held by (none: on none).
    using Find=std::function<std::optional<Own>(Dest,const std::array<double,3>&)>;
    using LoadedOn=std::function<std::optional<uint32_t>(uint32_t index)>;
    Desk(uint64_t me,std::string refBase):me_(me),refBase_(std::move(refBase)){}
    bool offerOpen() const;   // this porter's load offer is open (or on its way): the key takes it back
    // The key next to `target` (none: only a take-back): offer `choice` to be loaded onto it.
    Step press(const handover::Choice& choice,const std::optional<Target>& target,const std::array<double,3>& here,int64_t area,uint64_t now);
    void answered(const handover::Reply&,uint64_t now);
    void read(const handover::Answer&,uint64_t now);
    Step step(const std::vector<cargo::Record>& records,const std::array<double,3>& here,int64_t area,const Find& find,const LoadedOn& loadedOn,uint64_t now);
    bool busy() const;
    struct Counts { unsigned offered=0,handed=0,kept=0,restored=0,refused=0,accepted=0,received=0,loaded=0,beside=0; };
    const Counts& counts() const {return counts_;}
    std::string describe() const;
private:
    enum class Phase:uint8_t{Asking,Open,Withdrawing,Removing,Removed,Releasing,Cannot,Restore,Done,
                             Seen,Accepting,Accepted,Making,Loading,Stuck};
    struct Out { std::string ref,id,owner; Dest dest=Dest::Vehicle; uint8_t kind=0; uint32_t hash=0,index=0; uint64_t to=0,sentAt=0; Phase phase=Phase::Asking; bool removed=false,adopted=false; };
    struct In { std::string id,from; Dest dest=Dest::Vehicle; uint32_t hash=0,index=0,carrier=0; uint8_t slot=NoSlot; std::array<double,3> at{}; int64_t area=0;
                uint64_t sentAt=0; Phase phase=Phase::Seen; std::set<uint32_t> before; };
    Step pending_;std::vector<std::pair<handover::Say,uint64_t>> retry_;
    Step take(){Step s;std::swap(s,pending_);return s;}
    uint64_t me_;std::string refBase_;uint64_t serial_=0;
    std::map<std::string,Out> out_;std::map<std::string,In> in_;Counts counts_;
    std::set<std::string> ended_;   // loads onto this porter's vehicles that ended here (refused, done): not taken again
    Out* outById(const std::string& id);
    void line(const std::u16string& t){pending_.lines.push_back(t);}
    void note(const std::string& t){pending_.log.push_back(t);}
    void send(handover::Say s){pending_.say.push_back(std::move(s));}
};
}
