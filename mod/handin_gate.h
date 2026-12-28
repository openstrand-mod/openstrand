#pragma once
#include "image.h"
// Native hand-in command boundary, build 13300582. No voting or player policy. Layouts: game_offsets.md.
#include "orders.h"
#include "gamelayout.h"
#include <array>
namespace mod::handin {
constexpr uint64_t Table=0x3e7d280,Update=0x31a25d0,Destroy=0x3191b80;
constexpr size_t MaxGroups=256,MaxUnits=64,MaxCommands=32;
constexpr uint32_t Back=0xb;
constexpr uint64_t BatchAt=0x815c8;   // in the mission system: what the open hand-in page is about to hand in
enum class Choice:uint8_t {Complete,Partial,Omitted};
struct Unit {uint64_t cargo=0;uint8_t index=0,flags=0;};
struct Group {uint64_t order=0,record=0;Choice choice=Choice::Omitted;std::vector<Unit> units;};
struct Batch {bool known=false;uint32_t terminal=0;std::vector<Group> groups;};
using Read=discovery::Reader;
struct Page {bool known=false;uint64_t owner=0,object=0;};
Page readPage(const Read&,mod::ImageBase base);
Batch readBatch(const Read&,uint64_t batch);
bool complete(const Batch&);
std::string summary(const Batch&);
enum class Early {Unknown,No,Yes};
// required comes from validated resource metadata; rows are the local table read by the share planner.
// Missing/duplicate rows, unreadable metadata, and empty required sets mean Unknown, never all delivered.
Early early(const Group&,const std::vector<uint8_t>& required,const std::vector<orders::Unit>& rows,bool known);
enum class Verdict {Pass,Back};
using Decide=std::function<Verdict(const Batch&)>;
struct Memory {Read read;std::function<bool(uint64_t,const void*,size_t)> write;
    std::function<bool(uint64_t,size_t)> executable;};
struct Queue {bool known=false;uint32_t state=0,previous=0;uint64_t data=0;std::vector<uint32_t> commands;};
Queue readQueue(const Read&,uint64_t object);
bool confirm(const Queue&,uint32_t command);
struct Filter {bool ok=true,asked=false,back=false;};
// One decision for a native queued gesture, even if it contains duplicate confirms or is observed twice.
class Gate {
public:
    Filter filter(const Memory&,const Queue&,const Batch&,const Decide&);
    void reset(){seen_=blocked_=false;}
private:bool seen_=false,blocked_=false;
};
// Stable owner, seven slots, no RTTI prefix. Never move or copy while installed.
class Hook {
public:
    static constexpr size_t Slots=7,Tick=1,Delete=0;
    Hook()=default;Hook(const Hook&)=delete;Hook& operator=(const Hook&)=delete;
    bool install(const Memory&,uint64_t object,uint64_t table,uint64_t update,uint64_t destroy,uint64_t thunk,uint64_t dying);
    bool restore(const Memory&);void died(const Memory&);
    bool valid(const Memory&) const;
    bool dispatch(float dt,bool onThread,const std::function<bool()>& filter,const std::function<void(float)>& original);
    uint64_t object() const{return object_;}uint64_t copy() const{return reinterpret_cast<uint64_t>(table_.data());}
    uint64_t original(size_t slot) const{return slot==Tick?update_:destroy_;}
private:
    std::array<uint64_t,Slots> table_{};uint64_t object_=0,vtable_=0,update_=0,destroy_=0;bool inside_=false;
};
class Lab {
public:
    bool command(const std::string&,const std::string& stamp);
    Verdict decide(const Batch&);
    bool needed() const{return trace||blocks;}
    void reset(){trace=false;blocks=0;}
    bool trace=false;unsigned blocks=0;
};
namespace native {
using Log=std::function<void(const std::string&)>;
// Game-thread only, except shutdown. Unknown/loading UI restores the hook and clears pending lab blocks.
bool sync(const discovery::Sampler&,bool needed,bool trace,Decide,Log);
bool healthy();void shutdown();
std::string state(const discovery::Sampler&);
}
}
