#pragma once
// MULE cargo identity, read only, build 13300582. Reuses enemies::Mule's locator UUID, never the local carrier id.
#include "gamelayout.h"
#include "cargo.h"
#include "enemies.h"
#include <functional>
#include <optional>
#include <vector>
#include <string>
namespace mod::mulecargo {
enum class FixAction { None, Report, Replace };
// Keep-out always wins, including a claimed round whose case is outside the feed radius.
inline FixAction fixAction(bool claimed,bool carried,bool authority,uint32_t local,uint32_t fixed){
#ifndef MUTANT_MULECARGO_FIX_CLAIMED
    if(claimed)return FixAction::None;
#else
    (void)claimed;
#endif
#ifndef MUTANT_MULECARGO_FIX_DETACHED
    if(!carried)return FixAction::None;
#else
    (void)carried;
#endif
    if(!fixed){
#ifndef MUTANT_MULECARGO_FIX_AUTHORITY
        if(!authority)return FixAction::None;
#else
        (void)authority;
#endif
        return FixAction::Report;}
#ifndef MUTANT_MULECARGO_FIX_SAME
    if(fixed==local)return FixAction::None;
#else
    (void)local;
#endif
    return FixAction::Replace;
}
// The game-thread replacement: look the chosen item up, find the carrier and the local record, and only then delete the
// local record and make the chosen item on the same carrier (the game's own MULE fill call, 0x2c47290).
struct Replacement {
    std::string id;uint32_t index=0,carrier=0,hash=0,oldHash=0;uint64_t handle=0;float amount=0;bool friendly=false;
};
// The game calls behind the replacement; the pointers are opaque to the decision code (0 = absent). Faked in tests.
struct Native {
    std::function<uint64_t(uint32_t)> item;                       // catalogue item by name hash; 0 when absent or not ordinary cargo
    std::function<uint64_t(const Replacement&)> carrier;          // the MULE's baggage carrier; 0 when the MULE is not found
    std::function<uint64_t(const Replacement&)> record;           // the local record, only if its index still holds that handle
    std::function<uint8_t(uint64_t)> slotType;                    // the carrier slot type the item belongs in
    std::function<void(uint64_t)> erase;                          // delete that record (0x2ca00d0)
    std::function<uint64_t(uint64_t,uint64_t,uint8_t,bool)> create;   // (carrier, item, slot type, friendly) -> handle, 0 = nothing queued
    std::function<void(const Replacement&,uint64_t)> created;     // optional: called with the non-zero handle, so the ledger's amount can follow
};
// True when the item was queued on the MULE. Nothing is deleted unless the item, carrier and record were all found first.
bool replace(const Replacement&,const Native&,const std::function<void(const char*)>& note);
// The ledger's amount for a record the creator just made. The creator sets no amount (the record carries the item's default), so
// once the new record shows in the cargo manager it is checked against the round and, only then, the f32 at +0x100 is written.
constexpr unsigned AmountTicks=8;   // how many ticks the new record may take to show up; then the write is given up
struct AmountWatch {
    std::string id;uint64_t handle=0;uint32_t hash=0,carrier=0;uint8_t type=4;float amount=0;unsigned ticksLeft=AmountTicks;
};
struct AmountSeen {   // the record found under the handle
    uint32_t index=0;uint64_t handle=0;uint32_t hash=0,carrier=0;uint8_t type=0;float amount=0;
};
enum class AmountStep { Wait, Write, Equal, NoAmount, Mismatch, GiveUp };
// One tick of the watch. Write only for a seen record whose handle, item hash, category and carrier are the ones created, and
// only when the ledger amount is usable (finite, > 0, <= 1e6) and differs from the record's. Wait counts down to GiveUp.
AmountStep amountStep(AmountWatch&,const AmountSeen*);
std::string amountLine(const AmountWatch&,AmountStep,const AmountSeen*);
struct AmountNative {
    std::function<std::optional<AmountSeen>(uint64_t)> find;    // the record that holds this handle now
    std::function<bool(const AmountSeen&,float,float*)> write;  // validated write on the game thread; the value read back
};
// Runs one tick over all watches; a watch that is settled or given up is removed. Logs one line per outcome.
void amountTick(std::vector<AmountWatch>&,const AmountNative&,const std::function<void(const char*)>& note);
struct Mule {
    enemies::Mule actor;
    uint32_t carrier=game::GameActor::NoActor,name=0;
    uint64_t carrierPtr=0;   // *(actor+0xe58): the MULE's carrier component; a carried record's *(*(rec+0x90)+0x28) is the same pointer
};
std::string uuid(const std::array<uint8_t,16>&);
std::vector<Mule> read(const discovery::Sampler&,const std::vector<enemies::Mule>&);
// True when a record on a MULE carrier (location 2, carrier 8) is this MULE's: by carrier pointer, else id, else name, else the one standing MULE within 3 m.
bool carriedBy(const cargo::Record&,const Mule&,const std::vector<Mule>& all);
// Category 16 has no originating actor fields. Associate only a single downed MULE within 3 m; ambiguous drops stay local.
// All other origins require the carrier id, or a unique saved originating name (+fc) for a dropped category 4/5 record.
class Tracker {
public:
    void annotate(std::vector<cargo::Record>&,const std::vector<Mule>&,
                  const std::function<bool(const enemies::Mule&)>& authority);
private:
    std::map<uint64_t,std::string> seen_;
};
}
