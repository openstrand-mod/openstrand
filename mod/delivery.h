#pragma once
// Delivering an order's cargo the way the terminal does, in the game that owns the order (game_offsets.md, "The terminal's
// delivery chain"; docs/design/case-ledger.md, "Story units in the ledger"). A porter whose friend handed the order's cargo in
// elsewhere has the order under way in his own save with the units' arrived copies near its destination; the mission system
// only completes an order through the terminal's own chain, so this runs that chain with no terminal:
//   request builder 0x33bd3b0 at the order's delivery point -> evaluation 0x33b28e0 -> post 0x33b5ed0 -> request reset
//   0x28ba220 -> the result screen's order success 0x33b79d0 (0x33b8c80 in the other game mode) -> the leave's resets
//   0x33a1760 / 0x33a1500 -> the leave's deletion of the pieces taken 0x33b55e0.
// A 0 from either result-screen success function is not a refusal: both also answer 0 when the order is already queued
// for completion (their guard ends in 0x33a1890, which finds it in the event or released list). The job therefore
// classifies completion only from the order record's completed result (strong positive readback), never from that 0.
// The save gate: the six event lists at mission system +0x814f0 (+0x10 apart) must all count below 1 before the game's
// autosave step runs (0x3356c80), and the save processor asks the same (0x34204b0); the evaluation leaves three of them
// non-empty, so the chain ends the way the terminal ends it and the job checks the six counts.
// Pure rules (the game-free core, tested with mutants) and the Job state machine over `Game`, the game's side: the native one
// is the sites below behind byte pins, the tests give a fake mission system. Lab verb `deliver ID` (puppet_probe) until a live
// check proves it; the ledger's choice of the game that delivers is `choose`.
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace mod::delivery {
// ---- where the game does it (build 13300582, RVAs) -------------------------------------------------------------------
constexpr uint64_t Build=0x33bd3b0,Eval=0x33b28e0,Post=0x33b5ed0,Reset=0x28ba220,Success=0x33b79d0,SuccessOther=0x33b8c80,
                   LeaveDone=0x33a1760,LeaveDeferred=0x33a1500,LeaveDelete=0x33b55e0;
// The request the builder fills (the terminal's own, reset by 0x28ba220): +0 the delivery point id (i32), +8 the entries (i32
// count, +0x10 the array of 0x50-byte entries), +0x18 / +0x20 a second list (the post's). An entry: +0 the order's key, +0x10 its
// pieces (i32 count, +0x18 the array of 0x18-byte rows: +8 the DSBaggage2, +0x17 flags, bit 0 selected), +0x40 delivery
// selected (every piece the order wants is there), +0x44 a partial delivery. The evaluation runs only entries with +0x40 or +0x44.
constexpr uint64_t RequestBytes=0x80,ReqPoint=0,ReqCount=8,ReqEntries=0x10,EntryStride=0x50,EntryKey=0,EntryPieceCount=0x10,
                   EntryPieces=0x18,EntrySelected=0x40,EntryPartial=0x44,PieceStride=0x18,PieceBag=8,PieceFlags=0x17;
constexpr unsigned MaxEntries=64,MaxPieces=64;
constexpr uint8_t PieceSelected=1;
constexpr uint32_t BagDelivered=0x80;                 // DSBaggage2 +0x204 bit 7: the evaluation took the piece
// The static order record (orders.h): +0x38 the key, +0x2c the state, +0x2a the result. Its resource's getter of the first delivery
// point (virtual +0xd0: one of three functions, the ones orders.cpp lists) and that point's id (virtual +0x90), as the builder asks.
constexpr uint64_t OrderKey=0x38,OrderState=0x2c,OrderResult=0x2a,ResourceDestination=0xd0,PointIdSlot=0x90;
constexpr uint64_t DestinationGetters[3]={0x336b250,0x3366180,0x336d2e0};
// The completed list's own reset (LeaveDone): the game's free of its data (+0x81528) and the list zeroed (+0x81520, 16 bytes).
// The Xbox app's build has no such function (its leave 0x34030d0 does those steps inline): leaveDoneSteps() is them, with the
// allocator's free (null-safe in both builds). LeaveCall: the pinned leave's call of LeaveDone, the place of the inlined steps.
constexpr uint64_t Free=game::Engine::Free,CompletedHead=0x81520,CompletedData=0x81528,LeaveCall=0x3403101;
struct LeaveOps {
    std::function<bool(uint64_t,void*,size_t)> read;
    std::function<bool(uint64_t,const void*,size_t)> write;
    std::function<void(uint64_t)> free;
};
// false when the list's data is unreadable (nothing freed or written).
bool leaveDoneSteps(const LeaveOps&,uint64_t missionSystem);
// ---- the cargo id: the order's key with the unit in bits 48..53 (DSBaggage2 +0x18, unit rows at mission system +0x18) ----
constexpr unsigned SlotShift=48;
constexpr uint64_t SlotBits=0x3full<<SlotShift,KeyMask=~SlotBits;
inline uint64_t cargoId(uint64_t order,unsigned slot){
#ifdef MUTANT_DELIVERY_SLOT_BITS
    return (order&KeyMask)|(uint64_t(slot&0x3f)<<(SlotShift-16));
#else
    return (order&KeyMask)|(uint64_t(slot&0x3f)<<SlotShift);
#endif
}
inline uint64_t orderOf(uint64_t id){return id&KeyMask;}
inline unsigned slotOf(uint64_t id){return unsigned(id>>SlotShift&0x3f);}
// ---- the six lists ----------------------------------------------------------------------------------------------------
enum class List:uint8_t{Events=0,Released=1,Held=2,Completed=3,Deferred=4,Taken=5};   // +0x814f0, 0x81500, 0x81510, 0x81520, 0x81530, 0x81540
constexpr unsigned ListCount=6;
struct Counts { int32_t n[ListCount]{}; bool read=false; int32_t of(List l) const {return n[unsigned(l)];} };
// Every count below 1: the autosave step and the save processor may run. Unread counts are not open.
inline bool saveOpen(const Counts& c){
    if(!c.read)return false;
#ifdef MUTANT_DELIVERY_COUNTS_THREE
    return c.n[3]<1&&c.n[4]<1&&c.n[5]<1;
#else
    for(unsigned i=0;i<ListCount;++i)if(c.n[i]>=1)return false;
    return true;
#endif
}
// The lists a delivery of the mod's own may not start over: another delivery held open at a terminal (completed, deferred, taken).
inline bool heldOpen(const Counts& c){return !c.read||c.n[3]!=0||c.n[4]!=0||c.n[5]!=0;}
// ---- why a delivery did not run ---------------------------------------------------------------------------------------
enum class Why:uint8_t{Ok=0,Gate,NotReady,NoOrder,NotRunning,AlreadyDone,NotTerminal,NoPieces,Missing,Held,NoEntry,Elsewhere,
                       NotDeliverable,Partial,NotTaken,NoSuccess,NotCompleted,Deferred,CountsHeld,Fault,Unread,Timeout};
const char* whyText(Why);
// ---- the request the builder made, and what the mod changes in it ------------------------------------------------------
struct Piece { uint64_t bag=0,id=0; uint8_t flags=0; };                 // bag 0: a cargo slot of the order with no piece in this world
struct Entry { uint64_t order=0; std::vector<Piece> pieces; bool selected=false,partial=false; };
struct Request { int32_t point=-1; std::vector<Entry> entries; };
// What to write: `clear` entries lose their selected and partial bytes (another order's entry never runs), `select` the rows of
// entry `mine` get their selected bit (the builder adds the porter's other pieces of the order unselected).
struct Edit { bool run=false; Why why=Why::Ok; int mine=-1; std::vector<size_t> clear; std::vector<size_t> select; unsigned pieces=0; };
// `world`: the pieces of this order in this world not yet taken (the game's own cargo records); every one must be in the
// order's entry, or the order's completion would delete the ones left out (the leave's deletion takes every piece of the order).
Edit planRequest(const Request&,uint64_t order,unsigned world,bool allowPartial);
// ---- the gate before anything is called --------------------------------------------------------------------------------
struct Facts {
    bool on=true,ready=false,orderRead=false,running=false,completed=false,terminal=false;
    Counts counts;
    unsigned unitRows=0,pieces=0;   // the order's unit rows, and its pieces in this world (in use, not taken)
    bool byRows=false;              // finished through its rows: no piece has to be here
};
Why decide(const Facts&);
// ---- the game's side ---------------------------------------------------------------------------------------------------
struct OrderRead { bool read=false,running=false,completed=false,terminal=false; uint32_t point=0; };
class Game {
public:
    virtual ~Game()=default;
    virtual bool ready()=0;                                   // the mission system and its delivery object are there
    virtual Counts counts()=0;
    virtual OrderRead order(uint64_t key)=0;
    virtual unsigned unitRows(uint64_t key)=0;
    virtual std::vector<uint64_t> bags(uint64_t key)=0;       // the order's pieces in this world, in use and not taken
    virtual bool build(uint32_t point,const std::vector<uint64_t>& bags)=0;
    virtual Request request()=0;                              // the builder's request as it stands now
    virtual bool edit(const Edit&)=0;
    virtual void evaluate()=0;
    virtual void post()=0;
    virtual void reset()=0;
    virtual bool taken(uint64_t bag)=0;
    virtual std::vector<uint64_t> keys(List)=0;               // the order keys a list holds
    virtual int success(uint64_t key)=0;                      // 1 the result screen's success took it, 2 the other mode's, 0 neither
    virtual void leaveDone()=0;                               // 0x33a1760: the completed list emptied
    virtual void leaveDeferred()=0;                           // 0x33a1500: the deferred list emptied
    virtual void leaveDelete()=0;                             // 0x33b55e0: the pieces taken deleted (every piece of the orders in the taken list)
};
// ---- one delivery, a frame at a time ------------------------------------------------------------------------------------
struct Config {
    bool on=true,allowPartial=false;
    uint64_t heldMs=10000,completeMs=5000,countsMs=3000;     // wait for another delivery's lists, for the order to complete, for the counts to fall
};
enum class State:uint8_t{Idle,Waiting,Completing,Settling,Done,Failed};
class Job {
public:
    explicit Job(Config c={}):cfg_(c){}
    // `rows`: what runs in place of the request, its evaluation and its post, for an order whose cases are not all in this world: it
    // marks the order's rows and queues the completion (orders.h finishOrder, atTerminal), or says why not. The rest is the same.
    using Rows=std::function<bool(std::string& why)>;
    void start(uint64_t order,uint64_t now,Rows rows={});
    State step(Game&,uint64_t now);                           // one game-thread frame
    State state() const {return state_;}
    Why why() const {return why_;}
    uint64_t order() const {return order_;}
    const std::vector<std::string>& log() const {return log_;}
    std::vector<std::string> takeLog(){std::vector<std::string> out;out.swap(log_);return out;}
    bool chainRan() const {return ran_;}
private:
    void say(const std::string& line){log_.push_back(line);}
    void fail(Why w,const std::string& line){why_=w;state_=State::Failed;say(line);}
    void chain(Game&,const OrderRead&,uint64_t now);
    void byRows(Game&,uint64_t now);
    void success(Game&);
    void leaves(Game&,bool deletion);
    void settle(Game&,uint64_t now);
    Config cfg_;State state_=State::Idle;Why why_=Why::Ok;uint64_t order_=0,since_=0,phase_=0;
    bool ran_=false,incomplete_=false,deleted_=false,deferredNoted_=false,keptNoted_=false,successZero_=false;std::vector<std::string> log_;Rows rows_;
};
// ---- which game delivers: the case ledger's answer --------------------------------------------------------------------
// One unit of an order under way in this game. deliveredByOther: the ledger says another porter handed it in; here: this game has
// a piece of it (an arrived copy, or his own carried or lying); another holds or has it elsewhere when neither.
struct UnitFact { uint8_t unit=0; bool deliveredByOther=false,here=false; };
enum class Plan:uint8_t{Wait,Local,Arrive,Deliver};
struct Choice { Plan plan=Plan::Wait; std::vector<uint8_t> arrive; };
// Deliver: every unit is accounted for in this game (a piece here), at least one was handed in by another porter. Arrive: the
// units the ledger delivered that have no piece here yet (make the arrived copies first: caseledger Action::Arrive), nothing
// held by anyone else. Local: no other porter delivered anything, the porter hands his own in at the terminal. Wait otherwise.
Choice choose(bool running,const std::vector<UnitFact>&);
// ---- the game ------------------------------------------------------------------------------------------------------------
// Empty when every function's bytes are this build's, else the reason (a pin that differs refuses the whole chain).
std::string verify(const discovery::Sampler&);
// The native Game (Windows, game thread). null with `why` set when the pins differ or off Windows.
std::unique_ptr<Game> nativeGame(discovery::Sampler&,std::string* why);
const std::vector<codepins::Pin>& pinTable();           // the pins verify() checks on the pinned build (the offline uniqueness proof reads them)
const std::vector<codepins::Pin>& pinTable(const std::string& build);   // the pins of `build` (codepins::buildName)
// The lab's one job (puppet.cargo "deliver ID"): started on a game thread, stepped by tick().
class Lab {
public:
    bool start(discovery::Sampler&,uint64_t order,uint64_t now,std::string* why,Job::Rows rows={});
    // Steps the job; the lines it logged go to say. The job's final state is kept for status() until the next start.
    void tick(const std::function<void(const std::string&)>& say,uint64_t now);
    bool ok() const {return job_&&job_->state()==State::Done;}
    bool active() const {return job_&&(job_->state()==State::Waiting||job_->state()==State::Completing||job_->state()==State::Settling);}
    std::string status() const;
private:
    std::unique_ptr<Game> game_;std::unique_ptr<Job> job_;
};
Lab& lab();
}
