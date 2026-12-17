#pragma once
// Lab-only read-only probe of the game's mission start transition (config `lab_mission_start_probe`, off by default).
// It answers one live question: after an order has been accepted natively, does the game reach the Ready-to-Progress
// transition and run the mission graph's StartScript, and with which record/resource/cache facts? Every answer is a
// bounded `MSTART` log line; no game memory is written and each detour runs the original code unchanged.
//
// The three functions and their arguments (decompiled from build 13300582, 2026-12-12):
//   0x33481f0  the Ready-to-Progress start transition; rcx = instance I.
//   0x3348980  the progress half of the transition, called from 0x33481f0+0x302 with the same I.
//   0x33a6770  the StartScript runner; rcx = graph cache `*(S+0x30)`, rdx = mission record R.
// The Xbox app's build (docs/design/xbox.md) inlines the runner's cache lookup into the progress half and calls the rest,
// 0x1439738D0, only for a found graph: rcx = graph G, rdx = record R. Its place is that function, so on that build the
// programs line reads G from the first argument (found=1 always; a mission without a graph is not seen there).
// Instance I: +0x08 its resource M, +0x10 its record R, +0x20 u16 instance flags (bit 0 dirty).
// Record R: +0x00 the resource again, +0x08 the instance, +0x2a u8 result (1 not started, 2 under way/failed,
//   4 completed), +0x2c u16 state (1 available, 4 in progress, 8 failed, 16 success, 64 not available), +0x30 u32
//   record flags, +0x38 u64 mission id.
// DSMainMissionResource M: +0x130 is ProgressFact. Its vtable slot +0x160 (0x2f6c680) is `mov rax,[rcx+0x130]; ret`
//   (a pure getter), so this probe reads +0x130 directly instead of calling the game. A BooleanFact's ObjectUUID is
//   its 16 bytes at +0x08.
// Graph cache C: +0x08 the slot array, +0x14 the u32 slot count. A slot is 0x18 bytes: u32 used at +0x00, u64 mission
//   id at +0x08, graph pointer at +0x10. Graph G: StartScript program at +0x08, StartScriptDontExecWhenEntry at +0x10.
//
// Pure parts (offset decoding over a byte buffer, the allowlist, the rate limit, formatting, the bounded line ring) are
// unit-tested in missionstart_test.cpp; the detours exist only on Windows and only after the pinned prologues match.
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace mod::missionstart {

constexpr uint64_t TransitionRva=0x33481f0,ProgressRva=0x3348980,ProgramsRva=0x33a6770;
constexpr uint64_t FactDatabaseRva=game::FactDatabase::Slot;   // *(image+this): the global FactDatabase
constexpr uint64_t InstanceResource=0x08,InstanceRecord=0x10,InstanceFlags=0x20;
constexpr uint64_t RecordResult=0x2a,RecordState=0x2c,RecordFlags=0x30,RecordMission=0x38;
constexpr uint64_t ResourceProgressFact=0x130;
constexpr uint64_t CacheSlots=0x08,CacheCount=0x14,SlotUsed=0x00,SlotMission=0x08,SlotGraph=0x10,SlotSize=0x18;
constexpr uint64_t GraphProgram1=0x08,GraphProgram2=0x10;
constexpr size_t RecordBytes=0x40,InstanceBytes=0x28;
constexpr uint64_t DefaultMission=270;          // order 38, the only timed order with a validated native id
constexpr double DetailIntervalMs=1000;         // one detailed line per function and mission per second
constexpr size_t MaxRateSlots=16,MaxRing=256,MaxGraphSlots=4096;

enum class Fn:uint32_t {Transition=1,Progress=2,Programs=3};
bool xboxBuild(const mod::image::Map*);   // the Xbox app's build (its runner takes the graph, not the cache)
const char* fnName(Fn);

struct Instance {bool ok=false;uint64_t resource=0,record=0;uint16_t flags=0;};
bool decodeInstance(const uint8_t*,size_t,Instance&);
struct Record {bool ok=false;uint64_t mission=0;uint16_t state=0;uint8_t result=0;uint32_t flags=0;};
bool decodeRecord(const uint8_t*,size_t,Record&);
bool detailMission(uint64_t mission);            // the small allowlist (default: 270 only)

// One detailed line per function and mission per DetailIntervalMs. Every call is counted by the Probe; this refuses only
// the repeated log line. A full table refuses new function/mission pairs rather than growing without bound.
class Rate {
public:
    bool allow(Fn,uint64_t mission,double nowMs);
    uint64_t suppressed() const {return suppressed_;}
    void reset();
private:
    struct Slot {bool used=false;Fn fn=Fn::Transition;uint64_t mission=0;double at=0;};
    Slot slots_[MaxRateSlots];size_t used_=0;uint64_t suppressed_=0;
};

// What was read beside the record. Unknown values are reported as such, never guessed.
struct Detail {
    bool instanceRead=false;uint16_t instanceFlags=0;
    bool resourceRead=false;uint64_t progressFact=0;
    bool factDbRead=false;bool factDbPresent=false;
    bool uuidRead=false;uint8_t uuid[16]={};
    int graphFound=-1;          // -1 unknown, 0 no entry, 1 entry
    bool graphRead=false;       // the program pointers were read
    bool graphBounded=false;    // the cache's slot count was refused as absurd
    uint64_t graph=0,program1=0,program2=0;
};

std::string format(Fn,const Record&,const Detail&);
std::string countersLine(const struct Counts&);

// One call's result: detailed (LINE set), not on the allowlist, rate-limited, or no readable record.
enum class OutcomeKind:uint8_t {Other,Limited,Detailed};
struct Outcome {OutcomeKind kind=OutcomeKind::Other;Record record;Detail detail;std::string line;};
struct Counts {uint64_t calls[3]={};uint64_t detail=0,other=0,limited=0;};
Counts counts();   // the global probe's counters (the installed detours)

using Reader=std::function<bool(uint64_t,void*,size_t)>;
// The probe's state for one game: the rate limiter and the counters. handle() reads through READ (a fault-safe copy
// in the game), decodes the structures above, applies the allowlist and the rate limit, and formats one bounded line.
// It never writes to the game and never throws out of the caller's catch scope.
class Probe {
public:
    Outcome handle(Fn,uint64_t a0,uint64_t a1,mod::ImageBase base,double nowMs,const Reader& read);
    Counts counts() const {return counts_;}
    void reset();
private:
    Rate rate_;Counts counts_;
};

// The bounded line ring: push from the detour (any thread), drain on the game thread.
void push(const std::string&);
std::vector<std::string> drain();
uint64_t lost();
void observe(Fn,uint64_t a0,uint64_t a1);

// The stub that wraps a detour: log the arguments, restore every register, run the stolen prologue bytes and continue
// at BACK. Exposed for the test that checks the bytes; it is x86-64 (Windows ABI) only.
std::vector<uint8_t> stubBytes(uint32_t fn,const std::vector<uint8_t>& stolen,uint64_t back,uint64_t hook);

// Pins and detours. verify: "" when this build's prologues match; install refuses without it. Windows only.
const codepins::Table& pins();
std::string verify(const discovery::Sampler&);
void install(discovery::Sampler&);
void uninstall();
bool installed();
}
