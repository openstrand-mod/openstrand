#pragma once
// A lab instrument for the game's own interaction prompt (research/interaction-prompt-re.md, route (b)): the script
// export `DSPlayerSystem_sExportedRegisterActionIconInfo` adds a record to the player system's action-icon list, and the
// player-action update selects the nearest record the porter is near and facing; the HUD then draws the game's prompt
// (label, icon, bound key) for it. The verb here registers, moves and removes such records and reads what the game
// selected. Nothing is a feature: nothing is called unless a lab command asks. Build 13300582; every address an RVA.
//
// Lab (puppet_probe and the lab's command files, stamped; refused in a release build). Each line ends with the stamp:
//   prompt reg ID LABEL ARG4 ARG5 FLAG [X Y Z | body N] [angle DEG]   register record ID (1..0xffffffff). LABEL, ARG4, ARG5 are
//                                    unsigned 32-bit numbers (LABEL is the action label id: 9 Transfer, 0x12 Carry, 0x28 SendLike,
//                                    0x23 UsrLocation; ARG4 and ARG5 are not understood), FLAG is 0 or 1. The place is game axes
//                                    (z up); `body N` is the N-th (from 0) drawn other player's body at chest height (the default
//                                    is body 0). DEG (1..180, default 45) is the cone the porter must face the record within.
//   prompt at ID X Y Z | body N      move record ID: unregistered, then registered again (the game has no move export).
//   prompt clear ID | all            unregister one record, or every record this tool made.
//   prompt dump                      the game's list (count at +0x206a0, array at +0x206a8, 0x70-byte records) and, when the
//                                    player-action object is reached, the record it selected (+0xbc8) and its fields.
//   prompt follow ID N | off         each tick move record ID to body N's chest, so the prompt follows a walking body.
// Every verb answers with one `PROMPT ...` line saying what it did or why it refused.
//
// The input block (0x40 bytes, as the research reads 0x26e9ae0): three f64 at +0x00 (the place), 0x18..0x37 zero, the angle
// at +0x38 as the f32 bits the game copies into the record's +0x40 (radians). The game copies it; the mod keeps its own
// copy alive until the record is cleared anyway. The list is not locked: every call is on the game thread.
//
// Pure: parse, the block, the Lab state machine on injected calls and a sampler. Windows only: native().
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace mod::promptlab {
using Vec3=std::array<double,3>;
// The pinned functions: `RegisterRva` and `UnregisterRva` are one-jump thunks (the first to 0x26e9ae0, the second to 0x26ead80).
constexpr uint64_t RegisterRva=0x26e6fb0,UnregisterRva=0x26e75a0,RegisterBodyRva=0x26e9ae0,UnregisterBodyRva=0x26ead80;
constexpr uint64_t PlayerSystemGlobal=0x7be7980,ListCount=0x206a0,ListCapacity=0x206a4,ListArray=0x206a8;
// The pinned bytes of the two thunks (movzx eax,[rsp+0x30]; mov [rsp+0x30],al; jmp 0x26e9ae0 / jmp 0x26ead80).
constexpr uint8_t RegisterBytes[]={0x0f,0xb6,0x44,0x24,0x30,0x88,0x44,0x24,0x30,0xe9,0x22,0x2b,0x00,0x00};
constexpr uint8_t UnregisterBytes[]={0xe9,0xdb,0x37,0x00,0x00};
// The game's records.
constexpr size_t RecordSize=0x70,BlockSize=0x40,MaxMine=16,MaxDump=32;
constexpr uint32_t MaxList=4096;
constexpr uint64_t RecId=0x00,RecPlace=0x08,RecAngle=0x40,RecLabel=0x48,RecArg4=0x4c,RecFlag=0x55,RecArg5=0x58;
constexpr uint64_t BlockAngle=0x38;
// The player-action object: porter entity E -> controller C = *(E+0x5460) -> player state P = *(C+0x54a0) -> A = *(P+0x828).
constexpr uint64_t PorterController=0x5460,ControllerState=0x54a0,StateAction=0x828;
constexpr uint64_t ControllerVtable=0x3d6f488,StateVtable=0x3d82348,ActionVtable=0x3d82080;
constexpr uint64_t ActRecord=0xbc8,ActLabel=0xbd0,ActArg4=0xbd4,ActSelectCount=0xbf0;
constexpr double DefaultAngleDeg=45,ChestM=1.2,MoveEpsM=0.05,PlaceMaxM=1.0e6;

enum class Verb:uint8_t {Reg,At,Clear,Dump,Follow};
struct Command {
    Verb verb=Verb::Dump;
    uint32_t id=0,label=0,arg4=0,arg5=0;bool flag=false;
    bool all=false;                       // clear all / follow off
    std::optional<Vec3> place;            // game axes
    std::optional<uint32_t> body;         // 0-based index of the drawn other players (reg/at/follow)
    double angleDeg=DefaultAngleDeg;
};
// nullopt: not this verb or malformed (the caller prints the usage line).
std::optional<Command> parse(const std::string& line,const std::string& stamp);
const char* usage();
struct Gate {bool lab=false,release=false;};
const char* refusal(const Gate&);   // "" or why not

// The 0x40-byte input block for a place and a cone in degrees.
using Block=std::array<uint8_t,BlockSize>;
Block makeBlock(const Vec3& place,double angleDeg);
// "" when both thunks read as the pinned build and the player system's global holds a pointer.
std::string check(const discovery::Sampler&,uint64_t base);

// The game's calls; injected so the tests run game-free.
struct Native {
    std::function<void(const Block* block,uint32_t id,uint32_t label,uint32_t arg4,uint32_t arg5,bool flag)> registerInfo;
    std::function<void(uint32_t id)> unregisterInfo;
    std::string unavailable;
};
Native native(const discovery::Sampler&);   // throws off Windows

struct Frame {
    const discovery::Sampler* s=nullptr;uint64_t base=0,world=0,porter=0;bool inWorld=false;
    std::vector<Vec3> bodies;             // the drawn other players' feet, game axes, in the order `body N` counts
};
class Lab {
public:
    void bind(Native n){n_=std::move(n);bound_=true;}
    bool bound() const {return bound_;}
    // One verb's answer lines (a `PROMPT ...` line each). The gate is the caller's.
    std::vector<std::string> run(const Command&,const Frame&);
    // Each tick on the game thread: the follows, and a changed world drops the records.
    std::vector<std::string> frame(const Frame&);
    size_t records() const {return recs_.size();}
    bool active() const {return !recs_.empty();}
    // The mod's copy of record ID's block (nullptr: none).
    const Block* block(uint32_t id) const {auto it=recs_.find(id);return it==recs_.end()?nullptr:it->second.block.get();}
private:
    struct Rec {std::unique_ptr<Block> block;uint32_t label=0,arg4=0,arg5=0;bool flag=false;double angleDeg=DefaultAngleDeg;Vec3 place{};std::optional<uint32_t> follow;bool lost=false;};
    std::string gate(const Frame&) const;
    std::vector<std::string> drop(const Frame&,const char* why);
    bool listed(const Frame&,uint32_t id) const;
    bool put(uint32_t id,Rec& r);
    Native n_;bool bound_=false;uint64_t world_=0;
    std::map<uint32_t,Rec> recs_;
};
// What `dump` prints: the list and the selection (separate so a test reads them without the verb).
std::vector<std::string> dumpLines(const discovery::Sampler&,uint64_t base,uint64_t porter,const std::vector<uint32_t>& mine);
// The player-action object of a porter entity, vtables checked; why holds what stopped it.
std::optional<uint64_t> actionObject(const discovery::Sampler&,uint64_t base,uint64_t porter,std::string& why);
}
