#pragma once
// The cuff's order list follows the group (docs/reference/features/order-hide.md; config `order_hide`, `order_hide_apply`). A
// player can hide an order from the HUD and the cuff's list, or show it again. When one player does, the others' lists do the
// same: each game says its own change through the server (event kind `orderhide`, world/orderflags.h), and applies the group's
// latest change to its own order with the game's own setter. A change of this game's own that is newer than what it heard stands.
// A game that joins takes the group's state for the orders it has under way. The hidden bit is DSMissionInfo +0x30 bit 19; its getter
// 0x1433423D0, setter 0x143344CE0(info, hide) and the destination marker refresh 0x1433E1270 the setter calls when the order's
// "hidden or not active" changes come from Stranded Together (TrollTaylor/stranded-together@937adbe, native/mod/order_relay.cpp),
// checked against this build and re-made for many players (CREDITS.md).
//
// Pure apart from the game's setter at the end: the decisions are Follow's, the glue reads the table, says and applies.
#include "codepins.h"
#include "discovery.h"
#include "groupevents.h"
#include "orders.h"
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace mod::orderhide {
constexpr uint32_t HiddenBit=1u<<19;
constexpr uint64_t GetRva=0x33423d0,SetRva=0x3344ce0,RefreshRva=0x33e1270;
constexpr uint64_t FlagsOff=0x30,IdOff=0x38,StateOff=0x2c;
// What the order table says of one order here: its id, whether it is hidden, and where its record is (the setter's `info`).
struct Local {uint64_t mission=0;bool hidden=false;uint64_t record=0;};
// The orders under way (state Progress) that a player can hide: not the main orders (the cuff's toggle leaves them alone), by
// the category the orders reader gave. `details` maps an order id to its category byte (orders::Order::detail).
std::vector<Local> readLocals(const orders::Table&,const std::map<uint64_t,uint8_t>& details);
groupevents::Event toEvent(uint64_t mission,bool hidden);
struct Heard {bool ok=false;uint64_t mission=0;bool hidden=false;int64_t party=0;uint64_t stamp=0;double ageMs=0;std::string name;};
Heard fromEvent(const groupevents::Event&);
constexpr double RetryMs=3000;constexpr int RetryMax=3;
constexpr double SettleMs=2000;       // a change this soon after this game's own set is the game putting it back: not said
struct Set {uint64_t mission=0;bool hide=false;std::string why;};
struct Out {std::vector<groupevents::Event> say;std::vector<Set> set;std::vector<std::string> log;};
class Follow {
public:
    void hear(const Heard&,double nowMs);
    // One look at the orders under way here. apply: the setter may be called (off: what would be set is logged once). share: this
    // game is in the group's one shared story (storymode.h); outside it a hide or show here is not said to the group and the
    // group's is not applied here (this game still looks, so nothing is said at once when it joins one).
    Out step(const std::vector<Local>&,double nowMs,bool apply,bool share=true);
    // The glue tells how a set went (the game's own state is read back by the next step).
    void applied(uint64_t mission,bool ok,double nowMs);
    void newWorld(){orders_.clear();}
    size_t heard() const {return heard_.size();}
    uint64_t said() const {return said_;}
    uint64_t sets() const {return sets_;}
private:
    struct Hide {int64_t party=0;uint64_t stamp=0;bool hidden=false;double heardAt=0;};
    struct Order {bool known=false,last=false;double changedAt=-1e18,setAt=-1e18;int tries=0;int pending=-1;bool loggedWould=false;};
    std::map<uint64_t,std::map<int64_t,Hide>> heard_;std::map<uint64_t,Order> orders_;uint64_t said_=0,sets_=0;
};
// ---- The game ---------------------------------------------------------------------------------------------------------
const codepins::Table& pins();
std::string verify(const discovery::Sampler&);
// The setter: info is a record of the order table (Local::record). Game thread; throws when verify fails or off Windows.
std::function<void(uint64_t info,bool hide)> nativeSet(const discovery::Sampler&);
}
