#pragma once
// Shared-world cargo, first version: cargo one porter places in the world appears in the partner's world.
// Read side (read-only): the game's DSBaggage2Manager keeps 511 inline DSBaggage2 records (manager+20, stride 0x240):
// +18 slot, +20 state bits, +28 item definition (non-null when the record is in use), +38 world position (3 x f64,
// game axes), +c8 item hash. Write side: DSBaggage2Manager_sExportedCreateBaggage(item hash, transform) on the game
// thread (game_offsets.md, "Cargo"). Record +21 (state bits 8..15) is where the cargo is: 1 in the world, 2 on a carrier
// (porter, vehicle, cart or storage; research H7a). DeleteBaggage takes the record's index in the manager's array.
//
// Shared cargo has one id (Placement::id, the wire `ref`) in both worlds, chosen by whoever placed it. When either
// porter picks a shared item up (world -> porter) or it vanishes near him, he sends "taken" and the partner deletes
// its copy; if he puts it down again, that is a new placement with a new id. So an item is never in both worlds
// and carried in one of them.
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::cargo {
// slot: the record's 64-bit handle (+18), unique among the records in use (the game's own allocator 0x2c4dde0 scans
// for it). Ordinary cargo gets a counter; an order's cargo gets the order's id with the unit in bits 48..53, so the
// units of one order differ only above bit 32.
// mission: +b0, the order it belongs to (0 = none); unit: +dc, which of the order's cargo units it is. For order cargo
// only: item = the item's own hash (item +34; +c8 then holds the order's name for the case), type = +104 (1 main or
// sub order, 2 standard), flags = +204, flags2 = +208, life = +30, +34 (the case's two condition values).
// def: +28, the item's DSGameBaggageListItem; caseType: its TypeOfCase (+0x3b), read only where it is needed (NoCase: not read).
// amount: +100, the saved per-record amount (f32), initially the list item's Amount (+48) for CreateBaggage.
constexpr uint8_t NoCase=0xff;
struct Record { uint64_t slot=0; uint32_t state=0, hash=0; std::array<double,3> position{}; uint32_t holder=0, index=0; uint64_t mission=0; uint8_t unit=0;
                uint32_t item=0; uint8_t type=0; uint32_t flags=0, flags2=0; float life[2]{}; uint64_t def=0; uint8_t caseType=NoCase;
                int32_t point=-1; float amount=0; uint8_t carrier=0; uint32_t carrierId=0x1fffff; uint64_t carrierSlot=0,slotCarrier=0;
                uint32_t postConstruction=0; uint8_t postSlot=0;   // a MULE post's construction id and slot kind (worldpost.h), 0 when not on one
                std::array<uint8_t,16> origin{}; uint32_t source=0, actorName=0, carrierName=0;
                uint32_t generator=0, round=0;
                std::string mule; bool muleAuthority=false; uint32_t originActor=0,originName=0; };   // generator: the UniqueId of the lost-cargo generator whose history holds this record (0 none), round: its seed then (worldgen.h)   // +84: owner-local carrier id; +a0: terminal storage/claim point
// carrier: +80, EDSBaggage2CarrierType (1 Player, 2 Cart, 3 Truck, 4 Bike, 12 Ground: what the cargo menu stages, 0 unknown)
constexpr uint8_t CarrierPlayer=1,CarrierGround=12;
//   // game axes, z up;
// holder = +1c (candidate); index = position in the manager's array (what DeleteBaggage takes)
constexpr uint8_t InWorld=1,OnPorter=2;
inline uint8_t location(const Record& r){return uint8_t(r.state>>8);}
// Record +20 (state bits 0..7), the kind: a type byte the game derives from the list item (0x2cb2180; EDSBaggage2Type
// 0 Normal, 1 MainWeapon, 2 SubWeapon, 3 Item, 4 Cart, 5 Body, then 6 equipment and 7 raw-material contents). Not the
// category (that is +104). Live census 2026-12-07 (283 records): 7 on exactly the raw materials, 0 or 3 on ordinary
// cases, 0..2 on weapons, PCCs and ladders, 6 on equipment, 5 on the president's corpse (story cargo).
constexpr uint8_t KindNormal=0,KindCart=4,KindBody=5,KindMaterial=7;
// What the case ledger shares when a porter sets it down: every kind but a cart (its record makes a floating-carrier
// actor of its own) and a body (story cargo: a copy, or one deleted because it was picked up elsewhere, could break a story).
inline bool shareableKind(uint8_t kind){return kind!=KindCart&&kind!=KindBody;}
// The legacy two-player link (Sync below) shares raw materials only.
constexpr uint8_t SharedKind=KindMaterial;
// The hand-over's gear (handover.h): kind 0 with a weapon, PCC, ladder or anchor case type.
constexpr uint8_t PrivateKind=KindNormal;
// DSGameBaggageListItem +0x3b TypeOfCase (EDSGameBaggageListItem_BaggageCaseType, static 2026-11-21): 0 Normal,
// 1 LiquidOnly, 2 Weapon, 3 Item, 4 Equipment, 5 BBPod, 6 BodyBag, 7 Dummy, 8 Handcuffs, 9 Material, 10 Cart,
// 11 ConstractionMachine (the PCC), 12 Ladder, 13 Delicate, 14 Rope (the climbing anchor), 15 Vehicle, 16 LivingThing,
// 17 SmallDelicate, 18 ToxicGas.
constexpr uint64_t CaseTypeInItem=0x3b;
constexpr uint8_t CaseWeapon=2,CaseItem=3,CaseEquipment=4,CaseMachine=11,CaseLadder=12,CaseRope=14;
inline uint8_t kind(const Record& r){return uint8_t(r.state);}
inline bool shareable(const Record& r){return shareableKind(kind(r));}
// Every record in use. Empty when the manager is absent or does not look like one (wrong vtable).
// The game scans 0x1e98 records (0x2c55180) and a late save used records past 511 (live 2026-11-09: index 557).
// limit: how many records to read (at most MaxRecords); read in chunks to keep the copies few.
constexpr unsigned MaxRecords=0x1e98, FirstRecords=511;
// unreadable: research scan only; recover each record after a failed chunk and report skipped indexes. Ordinary
// scans keep their existing bulk-copy behaviour. readRecordField bounds every field to the inline table.
// buffer: the chunk copy's storage, kept by a caller that reads often (Snapshot) instead of 295 KB allocated per call.
std::vector<Record> readRecords(const discovery::Sampler&, uint64_t manager, uint64_t managerVtable, unsigned limit=FirstRecords,
                                std::vector<unsigned>* unreadable=nullptr, std::vector<uint8_t>* buffer=nullptr);
bool readRecordField(const discovery::Sampler&,uint64_t manager,unsigned index,unsigned offset,void*,size_t);
// How far the next quick scans must reach after a full one: past the highest record in use, never below FirstRecords.
unsigned scanLimit(const std::vector<Record>& fullScan);
// One read of the record table for every consumer (the case ledger, the hand-over and the partner link each read it every
// 250 ms and made a full scan of 4.5 MB every 4 s of their own). take() reads at most once per FreshMs: a consumer polls no
// faster than every 250 ms, so the copy it gets is always newer than its own last look. Quick reads reach the last full
// scan's mark (scanLimit); a full scan is made when fullMs has passed since the last one, or for another manager (a load).
// full: whether the records returned came from a full scan. The chunk buffer is kept between reads.
class Snapshot {
public:
    static constexpr uint64_t FreshMs=200;
    const std::vector<Record>& take(const discovery::Sampler&,uint64_t manager,uint64_t vtable,uint64_t now,uint64_t fullMs,bool* full=nullptr);
    unsigned reads() const {return reads_;}
    unsigned fullReads() const {return fulls_;}
    unsigned limit() const {return limit_;}
private:
    std::vector<Record> records_;std::vector<uint8_t> buffer_;uint64_t manager_=0,readAt_=0,fullAt_=0;
    bool read_=false,full_=false;unsigned limit_=FirstRecords,reads_=0,fulls_=0;
};
// The ids the game can make cargo of: its list-item table (DSBaggage2Manager's lookup 3439df0, a read-only hash map from
// an item's id to its DSGameBaggageListItem). CreateBaggage (2cd6b20) and CreateAndAddBaggageToPlayer (2cd6a60) queue
// any id; a spawn whose id no item has never resolves, the cargo manager never goes idle, and a private room's setup
// waits for that (0x2c40870, called from the room code): the room stays black or frozen for good (live 2026-12-06,
// st24: one create of such an id at Port KC, then an order's hand-in; the room never finished its setup).
// A case a terminal hands out has the case's own name hash at +c8, which no item has (carry_visual.h): ladders and
// climbing anchors fabricated there, for instance. Its list item's own id (+0x34) is the id to make it by.
// knownItem: set once on the game thread when the lookup is found; until then (and in game-free builds without one)
// every id counts as known, as before.
using KnownItem=std::function<bool(uint32_t)>;
void setKnownItem(KnownItem);
bool knownItem(uint32_t id);
// The id a record is shared and made by: +c8, or its list item's own id when +c8 is 0 (a shared crate from an online
// mission) or, for cargo of no order, when no item has +c8. An order's cargo keeps +c8: it is the case's name, which the
// game's order cargo creator takes (orderload.h).
uint32_t makeId(uint32_t c8,uint32_t own,bool orderCargo);
// Refusals of ids the game cannot make, counted per id: true on the 1st, 2nd, 4th, 8th... refusal (when to say so).
struct Refusals { std::map<uint32_t,unsigned> count; bool tell(uint32_t id); };
// mission and the fields after it are set only for a case of a shared order (Sync::shareMissions): orderload.h.
struct Placement { uint32_t hash=0; std::array<double,3> position{}; uint64_t id=0;   // game axes; id = shared id
                   uint64_t mission=0; uint8_t unit=0, type=0; uint32_t item=0, flags=0, flags2=0; float life[2]{}; };
// A pick-up (or a shared item gone) to report: the shared id when there is one, and the item and its last place on the
// ground, so the partner can find its copy even when the id is not known there (after a restart of either mod).
struct Taken { uint64_t id=0; uint32_t hash=0; std::array<double,3> position{}; };
// An item of another kind that was put down or picked up here and so stays local (logged, never sent).
struct Kept { uint32_t hash=0; uint8_t kind=0; bool pickedUp=false; };
// Decides what this porter has placed, and remembers what the partner placed here so it is never sent back.
class Sync {
public:
    // Constants in metres and milliseconds.
    // DropRange: how far from the porter something he held or put down may land (live 2026-11-07: while carried, a
    // record holds a carry-frame position near (100,100,20), not a world one, and keeps it for over a second after a
    // put-down from the cargo menu before the game writes the real place).
    // StagedMove: how far the porter must walk (path length) before a pick-up is reported (the cargo menu stages the
    // items next to him exactly like a pick-up and puts back what he leaves; he cannot move while it is open).
    static constexpr double HeldRange=2.5, AwayRange=3.0, NearRange=15.0, Still=0.05, MatchRange=0.5, FindRange=0.5, DropRange=40.0,
                            StagedMove=0.5, MoveRange=1.0;   // MoveRange: a shared item that settles farther than
                            // this from its known place (slid down a slope, carried off by a river) is moved for the partner
    // CarryWait: how long a just-put-down item may keep its carried position before it counts as its real place (the
    // carry frame lasted over a second live; it lies far from the porter, so it never counts while he is elsewhere).
    static constexpr uint64_t Settle=1000, HeldMemory=30000, ExpectFor=10000, CarryWait=5000;
    // One call per observation. The first call only learns what already exists (nothing is announced for it).
    std::vector<Placement> observe(const std::vector<Record>&, const std::array<double,3>& porter, uint64_t now);
    // A partner placement about to be created here: the record that appears for it is the partner's, not ours.
    void expect(const Placement&, uint64_t now);
    // Items this porter took since the last call (any pick-up from the ground; a shared item gone near him): send each.
    std::vector<Taken> takeTaken();
    // The partner took an item: forget it here (its removal is never sent back). Returns the record index to delete when
    // it lies in the world here. Found by shared id, or else as the nearest same item on the ground within FindRange of
    // where the partner picked it up; nothing when not found or this porter carries it too.
    std::optional<uint32_t> partnerTook(uint64_t id,uint32_t hash=0,const std::array<double,3>& at={});
    // Copies of partner items that were taken before they appeared here (placement and pick-up close together): record
    // indexes to delete now that they exist.
    std::vector<uint32_t> takeDoomed();
    // Items not shared (kind other than SharedKind) that were put down or picked up since the last call.
    std::vector<Kept> takeKept();
    // Ids for this porter's placements: base + 1, base + 2, ... (keep below 2^53: they travel as a wire t-field).
    void setIdBase(uint64_t base){nextId_=base;idBase_=base;}
    // What to send as the ref of a pick-up: its shared id, or for an item without one this run's tag (the id base: low
    // 20 bits zero, never an id), so the partner can tell items placed in this run apart (partnerTook decodes it).
    uint64_t wireRef(const Taken& t) const {return t.id?t.id:(idBase_&~uint64_t(0xfffff));}
    // Orders whose cargo is one shared load (orderload.h): their cases are shared whatever their kind, and a placement
    // of one names the order and the unit. Any other order's cargo (story cargo too) is handled as before.
    void shareMissions(std::vector<uint64_t> missions){missions_=std::move(missions);}
    size_t mirrored() const;
    bool mirrored(const Record& r) const {auto t=tracks_.find(r.slot);return t!=tracks_.end()&&t->second.mirror&&
        t->second.index==r.index&&t->second.hash==r.hash;}
    size_t pending() const {return expected_.size()+cancelled_.size();}   // expectations and cancellations still held
    size_t shared() const;
private:
    struct Track { uint32_t hash=0,index=0; std::array<double,3> position{}, carriedAt{}, stagedFrom{}, stagedPorter{};
                   std::array<double,3> restAt{}; bool resting=false;   // where the partner knows it lies
                   double stagedPath=0; uint64_t stillSince=0, heldAt=0, id=0, downAt=0; uint8_t where=0;
                   bool fresh=false, announced=false, mirror=false, putDown=false, learned=false, removed=false, local=false,
                        staged=false, lostToPartner=false; };
    std::map<uint64_t,Track> tracks_; bool primed_=false; uint64_t nextId_=0; std::vector<uint64_t> missions_;
    uint64_t idBase_=0;
    uint64_t nextIdNow(){if(((++nextId_)&0xfffff)==0)++nextId_;return nextId_;}   // never a run tag
    std::vector<std::pair<Placement,uint64_t>> expected_; std::vector<Taken> taken_; std::vector<Kept> kept_;std::vector<uint64_t> cancelled_; std::vector<uint32_t> doomed_;
};
}
