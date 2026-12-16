#pragma once
// What the partner carries (opt-in, config key `carry_visual`, off by default).
//
// Read side (read-only, static layout of build 13300582, game_offsets.md "Carried cargo"; not yet confirmed live):
//   porter entity (DSPlayerEntity) +54d0 -> its DSBaggage2CarrierComponent (vtable image+3dd9750)
//   component +50 -> the carrier: +10 slot count (i32), +18 slot pointer array
//   slot: +1 slot type (EDSBaggage2SlotType: 1 BackPack, 2/3 left/right arm, 4/5 waist, 6/7 left/right hand ...),
//         +18 stack count (i32), +20 stack pointer array
//   stack: +10 record count (i32), +18 pointer array to DSBaggage2 records (bottom first is assumed, unconfirmed)
//   record: one of the manager's inline records (manager+20+index*240); +28 its list item, +c8 a name hash of its own,
//   +20 kind, +90 the carrier that holds it (checked here: a record that names another carrier is skipped).
// The game walks the same chain itself (DSPlayerSystem DoesHaveBaggage 26e8610 -> 2c532f0 -> 2c53340 -> 2c53640).
//
// Show side: only a summary travels (item, slot, stack column and level, count; at most MaxEntries entries) as
// CARGO events of type 6, and the receiver keeps the latest complete summary. It never creates or moves a cargo
// record: a record held by the partner body would be the game's real cargo (saved, counted by the game's
// "does the porter have this item" checks, which walk every carrier). Drawing the summary on the partner body is
// left to a Sink; the mod's sink only logs until a purely visual attachment is proven live.
#include "discovery.h"
#include "../core/core.h"
#include "gamelayout.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mod::carry {
constexpr uint64_t PorterCarrier=game::DSPlayerEntity::CarrierComponent, CarrierObject=game::DSBaggage2CarrierComponent::Carrier, Slots=0x10, SlotArray=0x18, SlotType=0x1,
                   Stacks=0x18, StackArray=0x20, Items=0x10, ItemArray=0x18,
                   RecordBase=game::DSBaggage2Manager::Records, RecordStride=game::DSBaggage2Manager::RecordStride, RecordHash=game::DSBaggage2::Hash,
                   RecordKind=game::DSBaggage2::Kind, RecordHolder=game::DSBaggage2::CarrierSlot,   // see SlotCarrier
                   RecordItem=game::DSBaggage2::Item, ItemId=game::DSGameBaggageListItem::NameCode;   // the record's list item and its id (the item's NameCode)
// What a record is drawn as: its list item's id. Its own id (+c8) is that id only for a case made by item hash (0 on some):
// an order's cargo, and what a terminal hands out, has the case's own name hash there (game_offsets.md "Order cargo: how
// a cargo record becomes an order's"; live: four ladders, four values, one item). No definition has that hash, so the
// copy of such a case was drawn as the plain medium case, whatever its size and kind. `own` only when the list item
// cannot be read.
inline uint32_t itemName(const discovery::Sampler& s,uint64_t record,uint32_t own){
    uint64_t item=0;uint32_t id=0;
#ifdef MUTANT_CARRY_ITEM_OWN
    if(own)return own;                  // the record's own id first
#endif
#ifndef MUTANT_CARRY_ITEM
    if(s.read(record+RecordItem,&item,8)&&item&&s.read(item+ItemId,&id,4)&&id)return id;
#else
    (void)s;(void)record;(void)item;(void)id;
#endif
    return own;
}
// The game scans 0x1e98 records (0x2c55180); live 2026-11-09 the porter's stack used records up to index 557.
// ComponentVtable and RecordCount stay as aliases of the layout header: carry_place.cpp, the runtime and the tests of other modules use them.
constexpr uint64_t ComponentVtable=game::DSBaggage2CarrierComponent::Vtable;
constexpr unsigned RecordCount=game::DSBaggage2Manager::RecordCount;
// A record's holder (+0x90) is its SLOT, whose +0x28 is the carrier (native append 0x2c2b530; live 2026-11-09).
constexpr uint64_t SlotCarrier=game::DSBaggage2CarrierSlot::Carrier;
// Record +204 bit 5: the case's variant (its darker model and look; 0x2c488c0 passes it to the model selectors). Live
// 2026-11-09 every carried record of the Episode 3 save had it.
constexpr uint64_t RecordFlags=game::DSBaggage2::Flags;constexpr uint32_t RecordVariant=0x20;
constexpr size_t MaxSlots=48, MaxStacks=16, MaxLevels=32, MaxItems=64, MaxEntries=16;
constexpr uint8_t WireType=6;
// Slots that hold cargo on the body (EDSBaggage2SlotType 1..9); gear slots (weapons, shoes, suit, gloves, mask) and
// storage slots are not cargo on the porter.
inline bool cargoSlot(uint8_t s){
#ifndef MUTANT_CARRY_SLOT
    return s>=1&&s<=9;
#else
    return s!=0;
#endif
}
const char* slotName(uint8_t);
struct Item { uint32_t hash=0,index=0; uint8_t slot=0,column=0,level=0,kind=0; bool variant=false; };
// One run of identical items in one stack: where it starts and how many.
struct Entry { uint32_t hash=0; uint8_t slot=0,column=0,level=0,count=1; bool variant=false;
               bool operator==(const Entry& o) const {return hash==o.hash&&slot==o.slot&&column==o.column&&level==o.level&&count==o.count&&variant==o.variant;}
               bool operator!=(const Entry& o) const {return !(*this==o);} };
using Summary=std::vector<Entry>;
// Every carried item, in slot, stack and level order. nullopt when the chain is not readable or not what it should
// be (wrong vtable, counts out of range): the caller keeps what it had.
// Why a read failed (readCarried's optional out parameter): which check, where, and for a wrong vtable the one seen.
enum class Fail { None, NoManager, NoComponent, ComponentVtable, NoCarrier, Layout };
struct Why { Fail kind=Fail::None; const char* at=""; uint64_t seen=0; };
const char* failName(Fail);
std::optional<std::vector<Item>> readCarried(const discovery::Sampler&,uint64_t porterEntity,uint64_t componentVtable,uint64_t manager,Why* why=nullptr);
// The log line for a run of failed reads (tickCarry). The game leaves the porter without a readable carrier for
// seconds at a time around events and cutscenes (tester logs), and the reader tries again every tick, so a failure is
// not an event: one line when a run starts (what failed), a reminder at most once a minute, one when it ends. The sender
// keeps the last reading meanwhile (Sender::observe takes no read).
class Outage {
public:
    static constexpr uint64_t Remind=60000;
    // ok: the read worked this tick. Returns the line to log, or "" (most ticks).
    bool down() const {return down_;}
    std::string observe(bool ok,const Why& why,const char* context,uint64_t nowMs,mod::ImageBase imageBase);
private:
    bool down_=false; uint64_t since_=0,reminded_=0;
};
Summary summarise(const std::vector<Item>&);   // cargo slots only; runs grouped; at most MaxEntries entries
std::string describe(const Summary&);
// Wire: one type-6 CARGO event per entry (an empty summary is one event with total 0). item = hash; ref packs
// index (4 bits), total (5), slot (7), column (4), level (6), count (8), the summary's generation (16) and the
// variant (1): 51 bits.
std::vector<ds::CargoEvent> encode(const Summary&,uint16_t generation);
// Receiver: entries of one summary arrive in order (the core delivers in order, exactly once); the latest complete
// summary replaces the previous one. A broken run (a lost reconnect, a restarted sender) is dropped.
class Receiver {
public:
    std::optional<Summary> feed(const ds::CargoEvent&);
    void reset(){pending_.clear();active_=false;}
private:
    Summary pending_; bool active_=false; uint16_t generation_=0; uint8_t total_=0;
};
// Sender: sends the summary once it has stayed the same for Stable ms (the cargo menu stages items for a moment),
// at most once per MinGap ms, and again on every new connection (the partner may have restarted).
class Sender {
public:
    static constexpr uint64_t Stable=500, MinGap=1000;
    std::vector<ds::CargoEvent> observe(const std::optional<Summary>& read,bool connected,uint64_t now);
    const Summary& sent() const {return sent_;}
private:
    Summary candidate_,sent_; uint64_t since_=0,lastSend_=0; bool haveCandidate_=false,haveSent_=false,wasConnected_=false,resend_=false;
    uint16_t generation_=0;
};
// Where a summary is shown. attach: draw these items on the partner body (purely visual). hold: make a real cargo
// record held by the partner body; never used by View (kept so tests can prove it stays unused).
struct Sink {
    virtual ~Sink()=default;
    virtual void attach(const Summary&)=0;
    virtual void detach()=0;
    virtual void hold(uint32_t hash,uint8_t slot)=0;
};
class View {
public:
    void partner(const Summary&,Sink&);   // a complete summary from the partner
    void lost(Sink&);                     // the partner disconnected or is hidden
    const Summary& shown() const {return shown_;}
private:
    Summary shown_; bool attached_=false;
};
// One side of the exchange, as the mod and coop-partner run it: what this porter carries goes out, the partner's
// summary is shown. incoming() takes a received CARGO event and returns false for any other type (left to the cargo
// code). tick() returns the events to queue; when the connection drops, the partner's items are taken off.
class Exchange {
public:
    bool incoming(const ds::CargoEvent&,Sink&);
    std::vector<ds::CargoEvent> tick(const std::optional<Summary>& read,bool connected,uint64_t now,Sink&);
    const View& view() const {return view_;}
    const Sender& sender() const {return sender_;}
private:
    Sender sender_; Receiver receiver_; View view_; bool connected_=false;
};
// coop-partner --carry: "hash[:slot[:count]],..." (slot defaults to 1 BackPack, count to 1); "none" is empty.
std::optional<Summary> parseSpec(const std::string&);
}
