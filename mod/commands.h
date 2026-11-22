#pragma once
// The one way a test command reaches the mod's command handlers (docs/debug-menu.md). A command is one line,
// "VERB [ARGS...] STAMP\n", for one command file of the mod's folder (puppet.cargo, puppet.ride, ...). A test driver
// writes that file (one line, the run's stamp last); the debug menu (debugmenu.h, F7) posts the same line here.
// Each handler takes its next command with Runtime::takeCommand, which looks here first and then at the file, and parses
// it the same way whichever way it came, so the menu never has its own copy of a command.
//
// Pure: no game, no files. Thread-safe (the menu posts on the game thread; a few handlers run on the tick thread).
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
namespace mod::commands {
constexpr size_t MaxQueued=16;          // posted and not taken yet, all files together; more are refused
constexpr size_t MaxLine=256;           // a command line, stamp included (the command files are read up to 4096 bytes)
constexpr uint64_t TakeWithinMs=10000;  // a command no handler took in this time is dropped (its feature is off here)
// "VERB ARGS STAMP\n": the line a test driver writes into the command file. verbAndArgs is trimmed; "" when it is empty or holds a
// control character (a line break would make two commands of one).
std::string line(const std::string& verbAndArgs,const std::string& stamp);
// A command file's name as the mod's folder has it: "puppet." and lower-case letters only. Anything else is no file.
bool fileName(const std::string&);
struct Dropped {std::string file,text;};
class Inbox {
public:
    // false: refused (not a command file, an empty or too long line, or MaxQueued waiting).
    bool post(const std::string& file,const std::string& text,uint64_t now);
    bool pending(const std::string& file) const;
    std::optional<std::string> peek(const std::string& file) const;   // the next one, left in place
    std::optional<std::string> take(const std::string& file);         // the next one, in the order posted
    std::vector<Dropped> expire(uint64_t now);                         // those older than TakeWithinMs, removed
    size_t size() const;
    uint64_t posted() const;uint64_t taken() const;
private:
    struct Entry {std::string file,text;uint64_t at=0;};
    mutable std::mutex lock_;std::deque<Entry> queue_;uint64_t posted_=0,taken_=0;
};
}

// Debug actions: both puppet.debug and the F7 catalogue use this dispatcher. Native
// callbacks are supplied only by the validated game-thread runtime.
#include <array>
#include <functional>
namespace mod::commands {
enum class DebugKind { Heal,Health,Stamina,Battery,Material,Cargo,Truck,Bike,Replay,ReplayHere };
struct DebugAction {DebugKind kind=DebugKind::Heal;double value=0;std::array<double,3> at{};};
std::optional<DebugAction> parseDebug(const std::string&,const std::string& stamp);
struct DebugState {
    bool enabled=false,thread=false,healthy=false,world=false,room=false,controllable=false,busy=true,riding=true;
    uint64_t identity=0;
};
struct DebugApi {
    // Returns an explicit observed/queued/refused result; never infer success from a void request.
    std::function<std::string(const DebugAction&)> apply;
    std::function<bool()> enterRoom;
    std::function<bool(int)> replayCode; // receives code+256, including the porter flag call
};
class DebugActions {
public:
    std::string run(const DebugAction&,const DebugState&,const DebugApi&,uint64_t now);
    std::string poll(const DebugState&,const DebugApi&,uint64_t now);
    bool waiting() const {return code_!=0;}
private:
    int code_=0;uint64_t identity_=0,until_=0;
};
// Read-only guards used before new native requests. These offsets are evidence,
// not proof of the new composite actions; see game_offsets.md (UNVERIFIED).
namespace debugoffsets {
constexpr uint64_t Definitions=0x7c0dd98,Entries=0x158,Capacity=0x164,EntryStride=0x18,EntryKey=8,EntryDefinition=0x10,DefinitionName=0x34;
constexpr uint64_t Construction=0x7bf4960,FacilityCount=0x56a258,Facilities=0x56a260;
constexpr uint64_t FacilityId=0x30,FacilityType=0x34,FacilityMap=0x38,FacilityPosition=0x40,FacilityOwner=0xb2;
constexpr uint64_t PrivateRoomRequest=0x3411950;
}
using DebugRead=std::function<bool(uint64_t,void*,size_t)>;
bool debugCatalogueKey(const DebugRead&,uint64_t base,uint32_t key);
bool debugVehicleRoom(size_t requests);
uint64_t debugFacility(const DebugRead&,uint64_t base,int32_t map,const std::array<double,3>& here);
}
