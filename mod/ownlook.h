#pragma once
// A player keeps their own look (config key `keep_own_look`, on by default). When a start takes another player's save (the host's
// shared story save), the game loads it into this player's Sam: the inventory restore copies the glasses and cap colours and the
// suit colour from that save, and the cosmetics worn (glasses, cap, hats) are the other player's. This module remembers the
// player's own look, per player, in a small file of the mod's data folder, and puts it back into this copy's inventory once the
// world has settled. Everything here is game-free except the glue that finds the inventory (mod_runtime_ownlook.cpp).
//
// What a look is: the inventory's outfit bytes (+0x4BDC glasses A lens, +0x4BDD B lens, +0x4BDE A frame, +0x4BDF B frame, +0x4BE0 cap
// colour, +0x4BE1 suit colour; looks.h InventoryOutfit) and the worn flag of each cosmetic accessory in the inventory's accessory
// list (64 entries of 0x40 bytes at +0x37F9: the EDSSuitPartsId type at +0, the worn flag at +0x1D). Only head cosmetics: glasses A
// 0x0D, glasses B 0x0E, cap 0x0F, Santa cap 0x24, headcrab 0x31, hair ornament 0x32, cyphead 0x35. Never equipment (skeletons,
// shields, the Odradek, the hood, the harmonica, the glove: they change play) and never the unnamed 0x33 / 0x34.
// The design, the addresses and the rules are from Stranded Together (TrollTaylor/stranded-together@781ee2a, native/mod/
// guest_cosmetics.cpp and cosmetics_rules.hpp); the addresses were checked in the RE atlas (game_offsets.md).
//
// When: the launcher says whether the save this start loads is another player's (config `look_from_other`: the active playthrough
// still holds the host's save as taken, nothing of the player's own saved over it) and who the player is (`look_player`, the Steam
// account). A world is "ready" when the porter and its inventory check out; 3 s later its look is read:
//   - an own start (`fromOther` false): the look is the player's; it is remembered every 2 s (when it held over two reads 2 s apart: a
//     locker's or Fragile's preview is not a change yet), and nothing is written;
//   - a start from another player's save: the remembered look is written back (a byte at a time, read back 1.5 s later, at most 3
//     rounds per world), then the look is followed as above, so a change the player makes becomes the new remembered look. A
//     field the rounds could not bring back is held (the remembered value stays) until the world's value changes (the player's).
//     A player with no remembered look yet learns only the fields they change in this session (what the save shows is not theirs).
// An accessory the save does not list (a hat or glasses it has not unlocked) cannot be put on and is never forced: it stays
// remembered, and the log says which ones. An accessory worn that the remembered look does not wear is taken off (it is the other
// player's), before any is put on. Nothing is written while a menu or an event is on (`busy`), and a field the game keeps setting
// back is written at most 5 times in 10 s (then left alone in that world).
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
namespace mod::ownlook {
constexpr unsigned Bytes=6,Types=7,Fields=Bytes+Types,SuitByte=5;
constexpr uint8_t TypeId[Types]={0x0d,0x0e,0x0f,0x24,0x31,0x32,0x35};
// The largest value the game gives each byte (glasses colours 0..63, cap colour 0..24, suit colour 0..16). A byte outside is never
// written, nor remembered.
constexpr uint8_t ByteMax[Bytes]={63,63,63,63,24,16};
constexpr uint32_t AllFields=(1u<<Fields)-1;
constexpr uint64_t AccessoryList=0x37f9,AccessoryStride=0x40,AccessoryWorn=0x1d;
constexpr unsigned AccessoryCount=64;
const char* fieldName(unsigned field);
// The index in TypeId of an accessory type, -1 when it is not a cosmetic.
int typeIndex(uint8_t type);
bool byteOk(unsigned i,uint8_t v);
struct Look {
    uint8_t b[Bytes]={0xff,0xff,0xff,0xff,0xff,0xff};   // 0xff: unknown
    uint16_t have=0,worn=0;                              // bit i: the accessory list has an entry of TypeId[i] / it is worn
    uint32_t known=AllFields;                            // bit f: this look knows the field (a remembered look may know only some)
    bool valid=false;
};
// A field's value: a byte (0xff unknown), or an accessory: 1 worn, 0 not, 0xff no entry of that type here.
uint8_t field(const Look&,unsigned f);
bool same(const Look&,const Look&);
struct Write {unsigned field=0;uint8_t value=0;};
struct Plan {Write w[Fields];unsigned n=0;uint32_t missing=0;};   // missing: worn in the remembered look, no entry in this world
// What brings `now` (this world) to `mine` (the player's). `skip`: fields left alone. A byte is written when both values are valid and
// differ. An accessory with an entry here gets the remembered worn flag; one with no entry is never forced (missing). Every take-off
// comes before every put-on (never two hats for a frame).
Plan makePlan(const Look& mine,const Look& now,uint32_t skip);
// The remembered look taken from `now` (a world from the player's own save, steady). `hold` (bit f): a field the last restore could
// not bring back keeps the remembered value while the world still shows `atDone`'s (the other player's), and is taken (and
// released) once it changes (the player changed it). An accessory with no entry here keeps its remembered state. Returns the fields
// that changed; `hold` is updated. `only`: the fields it may take (a world from another player's save: the ones already known).
uint32_t refresh(Look& mine,const Look& now,uint32_t& hold,const Look& atDone,uint32_t only=AllFields);
// A player with no remembered look in a world from another player's save: the fields whose value now differs from `baseline` (the
// world as it settled) are the player's own change; they become known in `mine`. Returns the fields learnt.
uint32_t learn(Look& mine,const Look& now,const Look& baseline);
// The file: one line per player, "ownlook v1 <b0>..<b5> <have> <worn> <known>".
std::string encode(const Look&);
std::optional<Look> decode(const std::string&);
std::string describe(const Look&);
std::string describe(const Plan&);
std::string describeMask(uint32_t);
// The player's file in the mod's data folder: one per Steam account, so players who share a PC do not share a look.
std::string fileName(uint64_t player);
// The only bytes this module writes: the six outfit bytes and the worn flag of each of the 64 accessory entries, one byte at a time.
bool writable(uint64_t inventory,uint64_t address,size_t n);
// ---- The game's inventory (injected: the real one in the glue, a byte array in the test) ----
struct Inventory {
    discovery::Reader read;
    std::function<bool(uint64_t,const void*,size_t)> write;
    uint64_t at=0;   // the porter's inventory component, checked by the glue (looks.h inventoryOf)
};
struct Entries {uint64_t of[Types]={};};   // bit e: accessory entry e is of TypeId[i]
bool readLook(const Inventory&,Look&,Entries* entries=nullptr);
// 5 writes of one field in 10 s, then it is left alone in this world (the game keeps setting it back).
struct RewriteCap {
    static constexpr unsigned Max=5;static constexpr uint64_t WindowMs=10000;
    uint64_t from=0;unsigned n=0;bool tripped=false,started=false;
    bool allow(uint64_t now);
    void reset(){*this=RewriteCap{};}
};
// The plan's writes into the inventory, one byte each; an accessory entry's type is read again right before, and every write is read
// back. Returns how many fields were written and read back.
unsigned writePlan(const Plan&,const Inventory&,const Entries&,RewriteCap (&caps)[Fields],uint64_t now,const std::function<void(const std::string&)>& say);
// ---- When ----
enum class Act {None,Restore,Verify,Snapshot};
struct Watch {
    static constexpr uint64_t SettleMs=3000,VerifyMs=1500,SnapEveryMs=2000;
    static constexpr unsigned Rounds=3;
    enum class Phase {Waiting,Restoring,Steady};
    Phase phase=Phase::Waiting;bool any=false;uint64_t world=0,readySince=0,next=0;bool ready=false;unsigned round=0;
    // One tick. `world`: the porter's entity (0: none or not readable); busy: a menu or an event is on.
    Act step(uint64_t world,bool busy,uint64_t now);
    void done(uint64_t now){phase=Phase::Steady;next=now+SnapEveryMs;}   // the restore is over (nothing left, or the rounds ran out)
    bool steady(uint64_t world) const {return any&&phase==Phase::Steady&&world==this->world;}
};
// ---- The keeper ----
struct Store {   // the player's file (the glue: own-look-<player>.txt in the mod's data folder)
    std::function<std::string()> load;std::function<void(const std::string&)> save;
};
struct Counters {unsigned restores=0,writes=0,failed=0,gaveUp=0,snapshots=0;};
class Keeper {
public:
    using Say=std::function<void(const std::string&)>;
    Keeper(bool fromOther,Store store,Say say);
    // One game-thread tick. `world`: the porter's entity (0: none); inv: its inventory when it checks out, else nullptr.
    void tick(uint64_t now,uint64_t world,const Inventory* inv,bool busy);
    const Look& mine() const {return mine_;}
    const Counters& counters() const {return n_;}
    Watch::Phase phase() const {return watch_.phase;}
private:
    bool fromOther_;Store store_;Say say_;Look mine_,atDone_,baseline_,candidate_;uint32_t hold_=0;uint64_t world_=0;
    Watch watch_;RewriteCap caps_[Fields];uint32_t capTold_=0;bool readTold_=false,unknownTold_=false;Counters n_;
    void restore(const Inventory&,uint64_t now);
    void snapshot(const Inventory&,uint64_t now);
};
}
