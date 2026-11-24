#pragma once
// Direct MULE/Demens unit streaming and owned actor pools, build 13300582.
// See game_offsets.md "MULEs and Demens without a camp". No path or camp is borrowed.
#include "discovery.h"
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::muleat {
using Uuid=std::array<uint8_t,16>;
using Vec3=std::array<double,3>;
using Log=std::function<void(const std::string&)>;
enum class Kind {Mule,Demens,Friendly};
enum class Verb {At,Census,Release,Drop};
struct Request {Kind kind=Kind::Mule;uint32_t count=1;Vec3 at{};int weapon=-1;};
struct Command {Verb verb=Verb::Census;Request request;};
std::optional<Command> parse(const std::string&,const std::string& stamp);
const char* location(Kind);Uuid key(Kind);uint32_t muleType(Kind);
// Jobs/Strandbox supply these world conditions; only the command wrapper requires lab=true.
struct Gate {bool thread=false,loaded=false,play=false,lab=false;uint64_t porter=0,manager=0;};
struct Setup {uint32_t name=0,pad=0;Vec3 at{};std::array<float,9> rotation{{1,0,0,0,1,0,0,0,1}};
    uint32_t pad2=0;uint64_t locator=0,extra=0,config=0,variation=0;float lifetime=-1;uint32_t pad3=0;};
static_assert(sizeof(Setup)==0x70&&offsetof(Setup,locator)==0x48);
struct Pin {uint64_t rva;std::array<uint8_t,16> bytes;};
const std::vector<Pin>& pins();
struct Api {
    std::function<uint64_t(Kind)> open;
    std::function<void(uint64_t,uint8_t)> request;
    std::function<void(uint64_t)> unlink,list,unlist,destroy;
    std::function<uint64_t(uint64_t)> bodyOpen;
    std::function<uint64_t(uint64_t,uint32_t,uint64_t)> clone;
    std::function<uint64_t(const Vec3&)> locator;
    std::function<uint32_t(uint64_t,const Setup&)> insert;
    std::function<uint64_t(uint32_t)> find;
    std::function<bool(uint32_t)> release;
    std::function<void(uint64_t,const void*,size_t)> poke;
};
struct Stream {uint64_t ref=0,bodyRef=0;};
struct Owned {uint32_t id=0;uint64_t actor=0,locator=0;Uuid locatorKey{};};
struct Batch {Request request;uint64_t resource=0,unit=0;Uuid uuid{};bool listed=false;std::vector<Owned> actors;};
// A caller owns one State per job/editor group; release/drop affect only that State.
// At a load, actor ledgers are forgotten before any later operation. Held references are retained for a verified drop.
// parked: friendly pools muleat_drop leaves listed (empty of live actors) until the world changes: a game object keeps a
// raw pointer to a friendly MULE actor after its release (live sk5, 2026-11-24: a worker in 0x2b25980 called through
// object+0x750 into the freed pool after the drop). Forgotten without a call at a world change.
struct State {uint64_t porter=0,manager=0;std::array<Stream,3> streams{};std::vector<Batch> batches,parked;
    std::vector<Batch> retired;bool pending=false;Request wanted;uint32_t completed=0;std::string failure;};
// Typed API: spawn accepts requests asynchronously (tick finishes a stream); no lab gate.
bool spawn(const discovery::Sampler&,const Request&,const Gate&,const Api&,State&,const Log&);
void tick(const discovery::Sampler&,const Gate&,const Api&,State&,const Log&);
bool release(const discovery::Sampler&,const Gate&,const Api&,State&,const Log&);
bool drop(const discovery::Sampler&,const Gate&,const Api&,State&,const Log&);
void census(const discovery::Sampler&,const State&,const Log&);
void command(const discovery::Sampler&,const Command&,const Gate&,const Api&,State&,const Log&);
Api native(discovery::Sampler&);
}
