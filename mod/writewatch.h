#pragma once
// "Who writes this value": hardware data and execute breakpoints for research (lab only; research/write-watch.md has
// the usage and the questions it was made for). In `puppet.cargo`, stamped, needs `puppet_probe` and command files,
// refused in a release build:
//
//   watch ADDR [LEN] [w|rw|x] [SECS] [HITS]   arm one of the four x64 debug registers (DR0..DR3) on every thread of
//                                             the game; LEN 1|2|4|8 (default 4; x is always 1), w writes (default),
//                                             rw reads or writes, x execution; cleared after SECS (default 30, at most
//                                             600) or HITS hits (default 5000, at most 1000000), then reported
//   watch off [SLOT] | watch list             clear one or all; the slots, their threads and counts. `watch off`
//                                             (all) also ends the run: the next watches take slots 0, 1, 2, 3 in order
//                                             and `hit S` refuses a slot armed before it
//   watch selftest                            an execute watch on the frame loop's return (SelfTestRva, once a frame
//                                             on the game thread) for SelfTestSecs: its report says PASS or FAIL
//   watchreport [SLOT]                        the aggregated table: one WATCH line per distinct (RIP, caller)
//
// ADDR, then optional steps: `+0xN` / `-0xN` add, `*` reads the 8-byte pointer there (a chain: `porter +0x178 * +0x6c`):
//   0xADDRESS | image+0xRVA | porter | group G|last member M [actor|entity] | body N | gazer N | hunter N | hit S REG
//   group: a spawn-registry group's member (actor by default; a boss's actor is its catcher actor, its entity its body);
//   body: 0 the porter, then the other-player bodies nearest first; gazer: the Nth nearest
//   live gazer actor not hunting (+0x24 != 2), hunter: the Nth nearest hunting; hit S REG: register REG (rax rbx rcx
//   rdx rsi rdi r8 r9) at the first hit of slot S's first row, to chain a second watch from what the first one saw
//   (refused while that slot has no hit since it was armed in this run).
//
// How it works (Windows, writewatch.cpp): a vectored handler (EXCEPTION_SINGLE_STEP with our DR6 bits B0..B3) records
// per hit the thread, RIP, the value before (a shadow copy) and after, eight registers and a short stack (unwound from
// the hit's context), and counts identical (RIP, caller) pairs in a fixed table: no allocation, no lock it can wait
// on, nothing logged in the handler. A worker thread sets DR0..DR3/DR7 on every other thread of the process
// (Suspend/Get/SetThreadContext/Resume, nothing allocated while a thread is suspended), never on itself; threads
// started later are armed by its sweep within SweepMs. Slots another debugger or the game already uses on a thread
// are left alone there (counted `foreign`). Everything is cleared on every thread and the handler removed at the last
// `watch off`, a timeout, the hit limit and mod shutdown.
#include "discovery.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::writewatch {
constexpr unsigned Slots=4,MaxRows=32,Depth=6,Regs=8;
constexpr uint32_t DefaultSecs=30,MaxSecs=600,DefaultHits=5000,MaxHits=1000000;
constexpr unsigned NewLinesPerTick=8,SpinTries=4096;
constexpr uint64_t UserTop=0x00007fffffffffffull,SweepMs=1000,GraceMs=200,NewLinesEveryMs=500;
constexpr uint64_t SingleStepBit=0x4000;   // DR6 BS: a trap-flag step, not ours
constexpr uint64_t ResumeFlag=0x10000;     // EFLAGS RF: an execute breakpoint not taken again on return
inline const char* RegNames[Regs]={"rax","rbx","rcx","rdx","rsi","rdi","r8","r9"};
// The self-test's instruction: `test al,al` at 0x263d2ae, right after the main loop's per-frame call (`call
// [rax+0x1d8]` at 0x263d2a8). It is game_thread.h's FrameReturn: the mod's tick only runs from a stack with this
// return address, so it executes once a frame on the game thread whenever the mod's commands are read at all.
constexpr uint64_t SelfTestRva=0x263d2ae;constexpr uint32_t SelfTestSecs=5,SelfTestHits=300;

// ---- DR7 / DR6 --------------------------------------------------------------------------------------------------
enum class Type:uint8_t {Execute=0,Write=1,ReadWrite=3};   // the R/W field's values
const char* typeName(Type);
std::optional<uint64_t> lenField(unsigned len);   // the LEN field: 1 -> 0, 2 -> 1, 8 -> 2, 4 -> 3
uint64_t enableBits(unsigned slot);               // L and G of a slot
uint64_t slotMask(unsigned slot);                 // every DR7 bit a slot owns: L, G, R/W, LEN
uint64_t dr7Bits(unsigned slot,unsigned len,Type);   // L, R/W, LEN of an armed slot (0 for a bad slot or len)
unsigned slotsHit(uint64_t dr6,unsigned ours);
// Whether the handler may read the watched value at a hit: only for a write watch. An execute watch's address is code
// (the hit keeps rcx instead), and reading a read/write watch's address inside the handler hits that same watch again on
// this thread: the handler re-enters until the stack overflows (live 2026-11-27, `watch hit 0 rcx +0x50 * +0x48 2 rw`).
bool readsValue(Type);    // B0..B3 among `ours`; 0 when BS is set (someone's single step)
// One thread's DR7 merged with what we want: a slot whose bits are not what we last set there and are enabled is
// someone else's (foreign: left as it is); `write` the slots whose DRn we set (armed now, or ours before).
struct Merge {uint64_t dr7=0;unsigned write=0,foreign=0;};
Merge merge(uint64_t current,uint64_t ourLast,uint64_t wanted);
// The hit thread's registers on return from the handler: DR6's B0..B3 and BS cleared, RF set when an execute slot hit
// (else the instruction breaks again at once), a slot whose hit was Limit, Late or Idle disarmed on this thread at once
// (the worker clears the other threads).
enum class Took:uint8_t;
struct Resume {uint64_t dr7=0,dr6=0,eflags=0;};
Resume resume(uint64_t dr7,uint64_t dr6,uint64_t eflags,unsigned hit,const std::array<Took,Slots>&,const std::array<Type,Slots>&);

// ---- commands -----------------------------------------------------------------------------------------------------
enum class Base:uint8_t {Raw,Image,Porter,Member,Body,Gazer,Hunter,Hit};
struct Step {bool deref=false;int64_t add=0;};
struct Where {Base base=Base::Raw;uint64_t value=0;uint32_t group=0,member=0,index=0;bool last=false,entity=false;
    unsigned reg=0;std::vector<Step> steps;std::string text;};
struct Arm {Where where;unsigned len=4;Type type=Type::Write;uint32_t secs=DefaultSecs,hits=DefaultHits;bool selftest=false;};
enum class Verb:uint8_t {Arm,Off,List,Report};
struct Command {Verb verb=Verb::List;Arm arm;std::optional<unsigned> slot;std::string error;};
// "watch ... STAMP" / "watchreport [SLOT] STAMP": nothing for another verb or stamp; a Command with `error` for a
// watch line it cannot read.
std::optional<Command> parse(const std::string& line,const std::string& stamp);
// The steps from a base address (each `*` a guarded 8-byte read); nothing (and why) on a failed read or a null pointer.
using Read8=std::function<bool(uint64_t,uint64_t&)>;
std::optional<uint64_t> follow(uint64_t start,const std::vector<Step>&,const Read8&,std::string& why);
// `group last`: the newest (highest key) group `alive` accepts, 0 when none (a group's key grows over a game session, so
// a fixed key in a script names a group long gone).
template<class Groups,class Alive> uint32_t newestLive(const Groups& groups,Alive alive){
    uint32_t key=0;
    for(const auto& [k,g]:groups)if(alive(g)){
#ifndef MUTANT_WRITEWATCH_LAST
        key=k>key?k:key;
#else
        if(!key)key=k;
#endif
    }
    return key;}
// "" when the address can be watched: non-zero, user space, aligned to LEN.
std::string check(uint64_t address,unsigned len,Type);
struct Gate {bool lab=false,release=false,engine=true;std::string engineWhy;};
std::string refusal(const Gate&);   // "" when allowed

// ---- the hit table (the handler's side) --------------------------------------------------------------------------
struct Hit {uint64_t rip=0;uint64_t stack[Depth]{};uint8_t depth=0;uint32_t tid=0;uint64_t value=0;uint64_t regs[Regs]{};};
struct Row {uint64_t rip=0,caller=0;uint64_t stack[Depth]{};uint8_t depth=0;uint32_t count=0,tid=0,lastTid=0;
    uint64_t before=0,first=0,last=0;uint64_t regs[Regs]{},lastRegs[Regs]{};bool told=false;};
enum class Took:uint8_t {Recorded,Limit,Late,Busy,Idle};   // Limit: this hit reached HITS; Late: beyond it; Idle: closed
struct View {bool active=false;uint64_t address=0;unsigned len=0;Type type=Type::Write;};
struct Copy {View view;uint32_t hits=0,limit=0,rows=0,overflow=0,busy=0,late=0;std::array<Row,MaxRows> row{};};
class Table {
public:
    // A slot opened (its rows forgotten) or closed. `shadow` is the value when armed (the first hit's "before").
    void open(unsigned slot,uint64_t address,unsigned len,Type,uint32_t limit,uint64_t shadow);
    void close(unsigned slot);
    View view(unsigned slot) const;   // lock-free
    // From the handler: never waits longer than SpinTries; a key (RIP, first return address) is counted, a new one
    // takes a row while there are rows (else `overflow`).
    Took record(unsigned slot,const Hit&);
    bool copy(unsigned slot,Copy&) const;   // false when busy (try again later)
    bool tell(unsigned slot,unsigned row);  // marks a row reported as new; false when busy
    uint32_t hits(unsigned slot) const;
private:
    struct Slot {
        std::atomic<bool> active{false};std::atomic<uint64_t> address{0},shadow{0};std::atomic<unsigned> len{0};
        std::atomic<uint8_t> type{0};std::atomic<uint32_t> hits{0},busy{0},late{0};uint32_t limit=0,rows=0,overflow=0;
        mutable std::atomic_flag lock=ATOMIC_FLAG_INIT;std::array<Row,MaxRows> row{};
    };
    std::array<Slot,Slots> s_;
};

// ---- the controller (the tick's side: slots, limits, the wanted registers, lines) -----------------------------------
struct Desired {std::array<uint64_t,Slots> dr{};uint64_t dr7=0,generation=0;};
struct Format {uint64_t image=0,imageSize=0;std::function<std::string(uint64_t)> module;};   // module: "name+0x.." or ""
std::string where(uint64_t,const Format&);   // image+0x.., else module(at), else 0x..
struct EngineStatus {uint64_t applied=0;unsigned threads=0,failed=0,foreign=0,added=0;bool running=false;};
class Controller {
public:
    explicit Controller(Table& t):t_(t){}
    struct Armed {std::optional<unsigned> slot;std::string why;};
    // A free slot armed until now+SECS: the lowest not used in this run, else the lowest not armed (a cleared slot's
    // table is kept while a fresh slot is left); refused when all four are armed or the same address and type is.
    Armed arm(const Arm&,uint64_t address,uint64_t value,uint64_t now,const std::string& label);
    // The slots cleared. Without a slot it also ends the run (even with nothing armed): every slot is free for the next
    // run in order 0..3, and `hit S` no longer reads what an earlier run's slot S saw.
    std::vector<unsigned> off(std::optional<unsigned> slot);
    // Slots past their time or hit limit, cleared now, with the reason ("timeout", "hits").
    std::vector<std::pair<unsigned,std::string>> expire(uint64_t now);
    const Desired& desired() const {return d_;}
    bool any() const;
    // New rows as `WATCH new` lines, at most `max` per call (the rest at the next call).
    std::vector<std::string> fresh(const Format&,unsigned max=NewLinesPerTick);
    std::vector<std::string> report(std::optional<unsigned> slot,const Format&) const;
    std::vector<std::string> list(uint64_t now,const EngineStatus&) const;
    // Register `reg` at the first hit of the slot's first row, from the slot's arming in this run only: nothing (and
    // why) before a hit, for a slot never armed, or one armed before the last `watch off`.
    std::optional<uint64_t> reg(unsigned slot,unsigned reg,std::string* why=nullptr) const;
    std::string label(unsigned slot) const {return slot<Slots?m_[slot].label:"";}
private:
    struct Meta {bool used=false,armed=false,selftest=false;uint64_t address=0,until=0,run=0;unsigned len=0;Type type=Type::Write;
        uint32_t limit=0;std::string label,ended;};
    void publish();
    Table& t_;std::array<Meta,Slots> m_{};Desired d_{};uint64_t run_=0;
};
std::string rowLine(unsigned slot,unsigned index,const Row&,Type,unsigned len,const Format&,bool fresh);
// The self-test's verdict from its slot: PASS with a hit, FAIL once it ended without one, else still waiting.
std::string selftestVerdict(unsigned slot,uint32_t hits,bool armed,uint32_t tid,const std::string& ended);

// ---- the worker's thread bookkeeping (pure) -----------------------------------------------------------------------
// Which threads a sweep sets: every thread of the process not yet set for this generation of the wanted registers (a
// new generation: all of them; else threads started since and those whose last try failed). Exited threads are
// forgotten. `settled` once every known thread holds this generation: only then may the handler go.
class Sweep {
public:
    struct Todo {uint32_t tid=0;uint64_t last=0;bool fresh=false;};   // last: DR7 as we set it there; fresh: never set
    std::vector<Todo> plan(const std::vector<uint32_t>& tids,uint64_t generation);
    void done(uint32_t tid,uint64_t dr7,uint64_t generation);
    bool settled(uint64_t generation) const;
    size_t size() const {return set_.size();}
private:
    struct Entry {uint64_t dr7=0,generation=0;};
    std::vector<std::pair<uint32_t,Entry>> set_;
};

// ---- address helpers that read the game --------------------------------------------------------------------------
// The live gazer actors of the actor manager's gazer units, nearest first (on the ground), hunting (+0x24 2) or not.
struct Gazer {uint64_t actor=0;uint32_t state=0;double distance=0;};
std::vector<Gazer> gazers(const discovery::Sampler&,const std::array<double,3>& porter,bool hunting);

// ---- the Windows engine (stubs elsewhere) -------------------------------------------------------------------------
namespace engine {
Table& table();
bool available(std::string& why);   // false off Windows and in a release build
// The registers every thread should have. The first non-empty wish installs the handler and starts the worker; an
// empty one makes the worker clear every thread, wait GraceMs, remove the handler and end.
void want(const Desired&);
EngineStatus status();
void shutdown();   // blocking (bounded): every thread cleared, the handler removed, the worker joined
std::string module(uint64_t at);   // "name.dll+0x.." for a loaded module, "" otherwise (not for the handler)
}
}
