#pragma once
// The game's cargo records, read-only: the game's DSBaggage2Manager keeps 511 inline DSBaggage2 records (manager+20,
// stride 0x240): +18 slot, +20 state bits, +28 item definition (non-null when the record is in use), +38 world position
// (3 x f64, game axes), +c8 item hash. The game's CreateBaggage / DeleteBaggage are called by the modules that make
// or remove cargo (game_offsets.md, "Cargo"). Record +21 (state bits 8..15) is where the cargo is: 1 in the world, 2 on
// a carrier (porter, vehicle, cart or storage; research H7a). DeleteBaggage takes the record's index in the manager's
// array.
#include "discovery.h"
#include "gamelayout.h"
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
// sub order, 2 standard), flags = +204, flags2 = +208, life = +30, +34 (the condition of the container and of what is in it).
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
constexpr uint8_t KindNormal=0,KindMainWeapon=1,KindSubWeapon=2,KindCart=4,KindBody=5,KindMaterial=7;
// What the case ledger shares when a porter sets it down: every kind but a cart (its record makes a floating-carrier
// actor of its own) and a body (story cargo: a copy, or one deleted because it was picked up elsewhere, could break a story).
inline bool shareableKind(uint8_t kind){return kind!=KindCart&&kind!=KindBody;}
// Raw materials: the kind the vehicle load takes.
constexpr uint8_t SharedKind=KindMaterial;
// The kinds the hand-over's gear has (handover.h: a weapon, PCC, ladder or anchor case type): the game gives weapons,
// PCCs and ladders 1 (MainWeapon) or 2 (SubWeapon), a few weapons 0 (the census above).
inline bool gearKind(uint8_t k){return k==KindNormal||k==KindMainWeapon||k==KindSubWeapon;}
// DSGameBaggageListItem +0x3b TypeOfCase (EDSGameBaggageListItem_BaggageCaseType, static 2026-11-21): 0 Normal,
// 1 LiquidOnly, 2 Weapon, 3 Item, 4 Equipment, 5 BBPod, 6 BodyBag, 7 Dummy, 8 Handcuffs, 9 Material, 10 Cart,
// 11 ConstractionMachine (the PCC), 12 Ladder, 13 Delicate, 14 Rope (the climbing anchor), 15 Vehicle, 16 LivingThing,
// 17 SmallDelicate, 18 ToxicGas.
constexpr uint8_t CaseWeapon=2,CaseItem=3,CaseEquipment=4,CaseMachine=11,CaseLadder=12,CaseRope=14;
inline uint8_t kind(const Record& r){return uint8_t(r.state);}
inline bool shareable(const Record& r){return shareableKind(kind(r));}
// Every record in use. Empty when the manager is absent or does not look like one (wrong vtable).
// The game scans 0x1e98 records (0x2c55180) and a late save used records past 511 (live 2026-11-09: index 557).
// limit: how many records to read (at most MaxRecords); read in chunks to keep the copies few.
constexpr unsigned MaxRecords=game::DSBaggage2Manager::RecordCount, FirstRecords=511;   // MaxRecords: used by the runtime, tests and worldlab
// unreadable: research scan only; recover each record after a failed chunk and report skipped indexes. Ordinary
// scans keep their existing bulk-copy behaviour. readRecordField bounds every field to the inline table.
// buffer: the chunk copy's storage, kept by a caller that reads often (Snapshot) instead of 295 KB allocated per call.
std::vector<Record> readRecords(const discovery::Sampler&, uint64_t manager, uint64_t managerVtable, unsigned limit=FirstRecords,
                                std::vector<unsigned>* unreadable=nullptr, std::vector<uint8_t>* buffer=nullptr);
bool readRecordField(const discovery::Sampler&,uint64_t manager,unsigned index,unsigned offset,void*,size_t);
// How far the next quick scans must reach after a full one: past the highest record in use, never below FirstRecords.
unsigned scanLimit(const std::vector<Record>& fullScan);
// One read of the record table for every consumer (the case ledger and the hand-over each read it every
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
}
