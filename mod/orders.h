#pragma once
// Orders (orders.cpp): the game's static order table read-only, what the story orders do, the units of a shared order
// (UnitSync), the goals and the game's own finish and request calls (game_offsets.md, "Orders"). Which orders a group
// shares is grouporders.h.
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace mod::orders {
constexpr uint8_t WireType=12;                       // the ordered event stream's type for an order change
constexpr uint8_t Start=1,Success=2,Fail=3;          // what happened to an order (the wire value of grouporders)
constexpr uint16_t Available=1,Progress=4;           // the game's order state (+0x2c)
constexpr uint8_t Completed=4;                       // the game's order result (+0x2a): 1 not started, 2 under way, 4 completed
struct Order { uint64_t id=0; uint16_t state=0; uint8_t result=0,detail=0; };
// Category detail of the order's resource: 2 a standard delivery, 3 a standard collection.
inline bool shareable(const Order& o){return o.detail==2||o.detail==3;}
// Category detail 0 a main order, 1 a sub order: the story.
inline bool story(const Order& o){return o.detail==0||o.detail==1;}
// The static order table of the game's mission system, as one bulk copy: image+0x7c0aff8 -> +0x108 {count i32, data
// pointer}, records of 0xa0 bytes (+0 resource, +0x2a result, +0x2c state, +0x30 flags, +0x38 id). Every reader of the
// orders walks such a copy (board.h, together.h, ordernames.h too); Snapshot below shares one between them.
constexpr size_t RecordBytes=0xa0;
constexpr size_t RecordId=0x38;                 // u64
constexpr uint64_t ResourceCategory=0x46;       // u8 of the order's resource: 0 main, 1 sub
constexpr int32_t TableMax=8192;
struct Table {
    bool ok=false; uint64_t system=0,data=0; int32_t count=0; std::vector<uint8_t> blob;
    const uint8_t* record(int32_t i) const {return blob.data()+size_t(i)*RecordBytes;}
};
// ok: the table was readable (count may be 0).
inline Table readTable(const discovery::Sampler& s,mod::ImageBase base){
    Table t;uint64_t array=0;
    if(!s.read(base+game::DSMissionSystem::Slot,&t.system,8)||!t.system||!s.read(t.system+0x108,&array,8)||!array||!s.read(array,&t.count,4)||
       !s.read(array+8,&t.data,8)||t.count<0||t.count>TableMax||(t.count&&!t.data)){t.count=0;return t;}
    t.blob.resize(size_t(t.count)*RecordBytes);
    t.ok=!t.count||s.readOnce(t.data,t.blob.data(),t.blob.size());
    if(!t.ok){t.count=0;t.blob.clear();}
    return t;
}
// The static orders; empty when unreadable. details: a cache of each order's category detail (it never changes), filled
// as orders are first seen.
std::vector<Order> readOrders(const discovery::Sampler&,const Table&,std::map<uint64_t,uint8_t>& details);
std::vector<Order> readOrders(const discovery::Sampler&,mod::ImageBase base,std::map<uint64_t,uint8_t>& details);
// What the story orders do here, for the log and for the host's finished-order capture (storyfinish.h): every main or
// sub order whose state or result changed since the last look. The first look learns.
struct StoryMove { Order was,now; };
class StoryWatch {
public:
    std::vector<StoryMove> observe(const std::vector<Order>&);
    void reset(){seen_.clear();primed_=false;}
    uint32_t completed() const {return completed_;}       // story orders seen going to completed since the start
private:
    std::map<uint64_t,Order> seen_;bool primed_=false;uint32_t completed_=0;
};
// One cargo unit of an order (the game's table at mission system +0x18): state 1 not delivered, 2 delivered.
// row: where the row's state is, to mark it delivered here.
// packed (+4 after the state) and life (+0x10, +0x14: the cargo's two condition values) are what a real hand-in
// writes beside the state; the game's delivery screen and evaluation read them.
// extra: a row the order's own cargo list does not have (markExtra below).
struct Unit { uint64_t mission=0; uint8_t unit=0; uint16_t state=0; uint64_t stateAt=0; uint32_t packed=0; float life[2]{}; bool extra=false; };
constexpr uint16_t NotDelivered=1,Delivered=2;
constexpr uint8_t UnitBase=100;                      // an order change's `what` for "unit N delivered" is UnitBase+N
std::vector<Unit> readUnits(const discovery::Sampler&,mod::ImageBase base);
// What the evaluation of a hand-in writes into a unit's row, from its state on (0x33b28e0): delivered; 0x6000 with the case's
// place in the cargo list, here NoCase; its contents and its container; a cleared byte.
constexpr uint16_t RowTaken=0x6000,RowNoCase=0x1fff;
constexpr size_t RowPackedAt=4,RowContentsAt=0x10,RowContainerAt=0x14,RowByteAt=0x18;
void markDelivered(uint8_t* row,float contents,float container);
// How many cases a main or sub order asks for: the length of its resource's cargo list (count and capacity at CargoList).
// 0: an order without one, another kind of order, or unreadable. A story order can have a unit row beyond that list: one
// story order has nine cases and a tenth unit, a hidden bomb the game puts into the porter's private locker, and the terminal
// counts nine. Each player gets rid of their own, so it is no case: not counted, not missing, not shared, nothing waits for it.
constexpr uint64_t CargoList=0xe8;
int32_t cargoCount(const discovery::Sampler&,uint64_t resource);
void markExtra(const discovery::Sampler&,const Table&,std::vector<Unit>&);
// A split delivery: each unit one player hands in is marked delivered for the partner, so partial hand-ins add up.
class UnitSync {
public:
    // Units of the given (shareable, under way) orders that went from not delivered to delivered since the last
    // look, except those marked here for the partner. The first look learns.
    std::vector<Unit> observe(const std::vector<Unit>&,const std::vector<uint64_t>& missions);
    // The partner handed a unit in: the local row to mark, or null when it is unknown here or not waiting.
    const Unit* wanted(const std::vector<Unit>&,uint64_t mission,uint8_t unit) const;
    void applied(uint64_t mission,uint8_t unit){applied_[key(mission,unit)]=true;}
    static uint64_t key(uint64_t mission,uint8_t unit){return mission|(uint64_t(unit&0x3f)<<48);}
private:
    std::map<uint64_t,uint16_t> seen_;std::map<uint64_t,bool> applied_;bool primed_=false;
};
// Where the game wants an order delivered (lab, read-only: puppet.cargo "goal"). The game's own
// DSMissionInfo_GetGoalDeliveryPointPosition (0x335e630, a jump to 0x333d700): rcx points at an 8-byte holder whose
// content is the order's resource (the first field of the 0xa0-byte order record), rdx at 24 writable bytes that
// get three doubles; it returns al 1, or 0 when the resource has no goal delivery point. It asks the resource's
// virtual +0xd0 (the first of the delivery points) and, with none, +0x1a8 (the optional goal point of a main or sub
// order), then the point's virtual +0x80 (its world transform, whose first member is the position).
struct Goal {
    uint64_t id=0;uint32_t no=0;uint16_t state=0;uint8_t result=0,detail=0;
    bool found=false;double at[3]{};
    int points=-1;                 // the order's delivery points when the class is known, else -1
    std::string reason;            // why there is no position
};
using GoalCall=std::function<bool(const uint64_t* holder,double* out)>;
// The function's first bytes are the ones this build has (false: the call is never made).
bool goalSiteOk(const discovery::Sampler&);
// The Xbox app's build has no goal function: the same three virtual calls made here (object, vtable slot offset -> what it
// returns; read(address,to,n) copies the game's memory). False when there is no holder, no delivery point, or no position.
bool goalByVirtuals(const uint64_t* holder,double* out,const std::function<uint64_t(uint64_t object,uint32_t slot)>& call,const std::function<bool(uint64_t,void*,size_t)>& read);
const std::vector<mod::codepins::OnlyPin>& xboxGoalInline();   // the inlined copy's bytes (tests)
// The mission system's static orders: the one with `id`, or with id 0 every main order (category detail 0) and every
// order under way. Each order's resource is checked (readable, a vtable and the two virtual slots in the image, the
// first delivery point's vtable when the class is known) before the game's function is asked; `call` is that function.
std::vector<Goal> readGoals(const discovery::Sampler&,mod::ImageBase base,uint64_t id,const GoalCall& call);
std::vector<Goal> readGoals(const discovery::Sampler&,mod::ImageBase base,const Table&,uint64_t id,const GoalCall& call);
// "ORDER goal id 372d7 no 414 state 4 result 2 at x,y,z points 1", or "... none: reason".
std::string goalLine(const Goal&);
// The game's function with the signature check; throws when the bytes differ or off Windows.
GoalCall nativeGoal(discovery::Sampler&);
// The game's own requests: start (0x33b80a0), success (0x33b82d0), fail (0x33b75e0). Returns whether it was accepted.
std::function<bool(uint64_t id,uint8_t what)> nativeRequest(discovery::Sampler&);
// Finishing a main or sub order the way the delivery terminal does (lab only: puppet.cargo "finish N"). A success request
// (0x33b82d0) completes the order and runs no story; the terminal's routine (0x33b28e0) also triggers the order's logic
// graph with the hand-in's arguments, marks the order's instance (+0x20 |= 2) and queues a completion entry that the
// mission system's update (0x33b1410) turns into the success request. This does those three steps for an order whose
// cargo is all delivered already, with no terminal (id -1) and no cargo actors (an empty list). Refuses, with a reason,
// unless: main or sub order (category 0 or 1), key without the dynamic flags (bits 61, 62), state Progress, an instance,
// instance not marked already, every unit row of the order Delivered (and at least one), a resource on the terminal's
// ordinary branch (+0x74 bit 3 clear, +0x44 not 2 unless +0x48 is 3, not bit 7 with +0x48 3), the graph manager readable.
// "finish N": graph event, then the mark, then the entry. "finish N + 1000000000": no graph event (and no graph question).
constexpr uint32_t FinishNoGraph=1000000000u;
// atTerminal: the completion entry says a terminal took it, as a hand-in's does: the order waits in the completed list for the result
// screen's success (delivery.h calls it) and no page opens by itself. Without it the game shows the results page wherever the player is.
struct FinishAsk { uint64_t id=0; bool graph=true,atTerminal=false; };
inline FinishAsk finishAsk(uint32_t argument){
#ifdef MUTANT_FINISH_VARIANT
    return {argument%FinishNoGraph,true};
#endif
    return {argument%FinishNoGraph,argument<FinishNoGraph};}
struct FinishCalls {
    std::function<uint64_t(uint64_t table,uint64_t id)> record;                 // 0x333b210(S+0xa8, id, 0xff): the order's record or 0
    std::function<void(uint64_t graphs,uint64_t record,uint32_t terminal,const void* actors)> trigger;   // 0x33a5400
    std::function<bool(uint64_t graphs,uint64_t record)> decides;               // 0x33a6ab0: the graph's answer (resource +0x74 bit 11)
    std::function<bool(uint64_t at,uint16_t mask)> mark;                        // *(u16*)at |= mask in writable memory
    std::function<bool(uint64_t system,const void* entry)> push;                // 0x33b7700: queue a completion entry (0x18 bytes)
};
struct FinishResult { bool done=false; std::string reason; std::vector<std::string> steps; };
// The first bytes of the four functions used are this build's (false: nothing is called).
bool finishSitesOk(const discovery::Sampler&);
bool finishGraphOk(const discovery::Sampler&);          // the graph event's functions exist (not on the Xbox app's build)
const mod::codepins::Table& finishSites(bool graph);     // the tables (tests)
// The first argument of the record lookup: the records table (+0xa8 of the mission system) on the pinned build, the mission
// system itself on the Xbox build (its function adds the table's offset itself).
uint64_t recordArgument(const discovery::Sampler&,uint64_t table);
// The game's start, success and fail requests, as checked for this build (every build, not only Windows).
const mod::codepins::Table& requestSites();
std::string requestSitesWhy(const discovery::Sampler&);
FinishResult finishOrder(const discovery::Sampler&,mod::ImageBase base,const FinishAsk&,const FinishCalls&);
FinishCalls nativeFinish(discovery::Sampler&);   // throws when the bytes differ or off Windows
// The order table and the unit table, read at most once per FreshMs for every consumer (the story cases, group orders,
// deliveries together, the board, the cutscene vote, the host's finish and the partner's orders each read them on their
// own clock, about 14 walks a second in group play). A consumer polls no faster than every 250 ms, so a copy younger than
// FreshMs is always newer than its own last look. One category cache for all of them, dropped when the mission system
// changes (a load).
class Snapshot {
public:
    static constexpr uint64_t FreshMs=200;
    // maxAge 0: read now (a caller that hands the records' resource pointers to the game: readGoals); the others share it.
    const Table& table(const discovery::Sampler&,mod::ImageBase base,uint64_t now,uint64_t maxAge=FreshMs);
    std::vector<Order> orders(const discovery::Sampler&,mod::ImageBase base,uint64_t now,uint64_t maxAge=FreshMs);
    const std::vector<Unit>& units(const discovery::Sampler&,mod::ImageBase base,uint64_t now);
    unsigned tableReads() const {return tableReads_;}
    unsigned unitReads() const {return unitReads_;}
private:
    Table table_;std::vector<Unit> units_;uint64_t tableAt_=0,unitsAt_=0,detailsOf_=0;bool tableRead_=false,unitsRead_=false;
    unsigned tableReads_=0,unitReads_=0;std::map<uint64_t,uint8_t> details_;
};
}
