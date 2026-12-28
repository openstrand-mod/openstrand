#pragma once
// A lab instrument for the game's own interaction prompt (research/interaction-prompt-re.md, route (b)): the script
// export `DSPlayerSystem_sExportedRegisterActionIconInfo` adds a record to the player system's action-icon list, and the
// player-action update selects the nearest record the porter is near and facing; the HUD then draws the game's prompt
// (label, icon, bound key) for it. The verb here registers, moves and removes such records and reads what the game
// selected. Nothing is a feature: nothing is called unless a lab command asks. Build 13300582; every address an RVA.
//
// Lab (puppet_probe and the lab's command files, stamped; refused in a release build). Each line ends with the stamp:
//   prompt reg ID SLOT LABEL ARG5 FLAG [X Y Z | body N] [angle DEG]   register record ID (1..0xffffffff, not the game's own cargo id
//                                    0x265fb434). SLOT (record +0x48) is the pad-action slot 0..0x49 (3 = Action, 2 = Access, 9 = Sprint,
//                                    0xa = Pickup; it picks the bound key, not the text). LABEL (record +0x4c) is the localized label id
//                                    the game translates through its table (0x27a2030): 0..0xe8 except 0xbc (9 Transfer, 0x12 Carry,
//                                    0x23 UsrLocation, 0x28 SendLike; 0 gives no row). ARG5 is the mission-notification id sent when the
//                                    prompt completes; FLAG (0 or 1) is the availability byte (1 = shown enabled). The place is game axes
//                                    (z up); `body N` is the N-th (from 0) drawn other player's body at chest height (default body 0).
//                                    DEG (1..180, default 45) is the cone the porter must face the record within: it is written to the
//                                    game's record at +0x50, the limit the selector tests (the copied input angle at +0x40 is not read).
//   prompt at ID X Y Z | body N      move record ID: unregistered, then registered again (the game has no move export).
//   prompt clear ID | all            unregister one record, or every record this tool made.
//   prompt dump                      the game's list (count at +0x206a0, array at +0x206a8, 0x70-byte records) and, when the
//                                    player-action object is reached, the record it selected (+0xbc8) and its fields.
//   prompt follow ID N | off         each tick move record ID to body N's chest, so the prompt follows a walking body.
//   prompt gates                     read only: every test of the selector that does not depend on the records (controller state,
//                                    context, cooldown) and, for each record of the mod's own, its limit, planar angle, height
//                                    difference and the pad-action arbitration. Unreadable values are printed `unknown`.
//   prompt project ID                the game's camera projection gate (0x26ec300) on record ID's point raised by 1 m; logs the bool
//                                    and the maximum magnitude. Refused unless the function's first bytes read as build 13300582.
//   prompt row LABEL FUNCTION [body N RANGE]   the direct HUD row (research "R3"/"R4"): the mod adds its own row to the game's action HUD
//                                    (eight rows at A+0x20+0x40*i, A=*(U+0x58), U=*(image+0x7c00128)) right after the game's producer
//                                    0x27d1460 has built the frame's rows, through the call at 0x27da09b (the original call bytes are checked
//                                    and the call goes through the mod's own function). LABEL is the localized label (as `reg`), FUNCTION the
//                                    EDSFunction whose bound key the row shows (0..0x14a; 0xf3 is Action). Every frame the row is added again
//                                    (the producer clears the rows it does not use), into an inactive row, with a stable token; it shows no
//                                    world position. With `body N RANGE` it shows only while the porter is within RANGE metres (planar) of
//                                    body N and faces it within 45 degrees (as `gates` computes the heading). The row is refused (logged
//                                    once per change) in the HUD's special mode (A+0x220), with all eight rows in use, with a null input device
//                                    or input source 7, and when the game is not in play. Presentation only: no cargo call, no mission
//                                    notification, no key handling.
//   prompt row add LABEL FUNCTION    adds details row 1 after action row 0; shares its body/range/facing guards. Two rows maximum.
//   prompt row off                   stops adding; removes both rows only while their distinct tokens are still in them.
//   prompt row dump                  logs the eight rows (active byte, token, action, label, the two descriptors, +0x28/+0x29) and A+0x220.
//   prompt row text [N] [UTF16HEX]    sets at most 256 UTF-16 code units (four hex digits each, valid surrogate pairs, LF allowed).
//                                    N is the logical mod row (0 action, 1 details; default 0). No payload restores its native label.
//                                    LF does not grow row spacing: use row 1 for details. Sets both owned text elements after update.
//   prompt row key VK                action row: a letter, digit, F1..F12, Insert, Delete, Home, End as its Windows VK; binding tag 2 (tag 1 is mouse).
//                                    Uses the loaded normal keycap or one separately streamed from its native object reference.
//   prompt row elements              queues a read of all eight renderer items' text/glyph pointers and UTF-16 text on its callback.
//   prompt row keycaps               logs the loaded native keyboard table again on the renderer callback (no new row).
// The renderer hook wraps vtable slot 11 (0x3e43900 -> 0x304ae20), checked along with all called string/glyph targets.
// Both source and cached renderer tokens must be the mod's. Off clears overrides; native setup restores any reused item.
// Missing H uses a separate native-constructed runtime entry and the resource's object refs, never native-table insertion.
// The native pair destructor cancels/unregisters/releases its two streams on off/world/resource change and DLL unload.
// Every verb answers with one `PROMPT ...` line saying what it did or why it refused (`gates` with one line per group; `row` also logs from the HUD's frames: `PROMPT row showing`, `stopped`, `refused`).
//
// The input block (0x40 bytes, as the research reads 0x26e9ae0): three f64 at +0x00 (the place), 0x18..0x37 zero, the angle
// at +0x38 as the f32 bits the game copies into the record's +0x40 (radians; the selector never reads it, so the mod always
// passes the default 45 degrees). The game copies it; the mod keeps its own copy alive until the record is cleared anyway. The
// list is not locked: every call is on the game thread. A non-default cone is written after the registration into the record
// found in the list by its id (re-checked first), and again every time the mod registers the id again.
//
// Pure: parse, the block, the Lab state machine on injected calls and a sampler. Windows only: native().
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include "hudrow.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
namespace mod::promptlab {
using namespace mod::hudrow;
using Vec3=std::array<double,3>;
// The pinned functions: `RegisterRva` and `UnregisterRva` are one-jump thunks (the first to 0x26e9ae0, the second to 0x26ead80).
constexpr uint64_t RegisterRva=0x26e6fb0,UnregisterRva=0x26e75a0,RegisterBodyRva=0x26e9ae0,UnregisterBodyRva=0x26ead80,ProjectRva=0x26ec300;
constexpr uint64_t ListCount=0x206a0,ListCapacity=0x206a4,ListArray=0x206a8;
// The pinned bytes of the two thunks (movzx eax,[rsp+0x30]; mov [rsp+0x30],al; jmp 0x26e9ae0 / jmp 0x26ead80).
constexpr uint8_t RegisterBytes[]={0x0f,0xb6,0x44,0x24,0x30,0x88,0x44,0x24,0x30,0xe9,0x22,0x2b,0x00,0x00};
constexpr uint8_t UnregisterBytes[]={0xe9,0xdb,0x37,0x00,0x00};
// The unregister export as a pin: the Xbox build's own bytes (it loads the player system into rcx, the id stays in edx).
const codepins::Pin& unregisterPin();
// The first bytes of the projection gate 0x26ec300 (bool f(const double point[3], float limit, float* max)): mov [rsp+8],rbx; push rdi;
// sub rsp,0xb0; mov rdi,rcx; vmovaps [rsp+0xa0],xmm6; mov rcx,[rip+...] (the displacement is not pinned).
constexpr uint8_t ProjectBytes[]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x81,0xec,0xb0,0x00,0x00,0x00,0x48,0x8b,0xf9,0xc5,0xf8,0x29,0xb4,0x24,0xa0,0x00,0x00,0x00,0x48,0x8b,0x0d};
constexpr float ProjectLimit=0.8f;constexpr double ProjectRaiseM=1.0;
// The game's records.
constexpr size_t RecordSize=0x70,BlockSize=0x40,MaxMine=16,MaxDump=32;
constexpr uint32_t MaxList=4096;
// +0x40 the copied input angle (never read by the selector), +0x48 the pad-action slot, +0x4c the localized label (arg4 of the export),
// +0x50 the facing limit the selector tests (f32 radians, 45 degrees from the registration), +0x55 the availability byte, +0x58 arg5.
constexpr uint64_t RecId=0x00,RecPlace=0x08,RecAngle=0x40,RecSlot=0x48,RecLabel=0x4c,RecLimit=0x50,RecFlag=0x55,RecArg5=0x58;
constexpr uint32_t SpecialId=0x265fb434,MaxSlot=0x4a,MaxLabel=0xe8,SkipLabel=0xbc;
constexpr uint64_t BlockAngle=0x38;
// The player-action object: porter entity E -> controller C = *(E+0x5460) -> player state P = *(C+0x54a0) -> A = *(P+0x828).
constexpr uint64_t PorterController=0x5460,ControllerState=0x54a0,StateAction=0x828;
constexpr uint64_t ActionVtable=ActionVtableRva;   // the pinned build's; the build's own is actionVtable(base) (hudrow.h)
constexpr uint64_t ActRecord=0xbc8,ActSlot=0xbd0,ActAction=0xbd4,ActSelectCount=0xbf0;
// The selector's other inputs (research "R1"): S = the player-action object.
constexpr uint64_t ActController=0x28,ActPorterEntity=0x30,ActContextHolder=0x50,ActPad=0x60,ActCooldown=0xc24;
constexpr uint64_t CtlState=0x54b8,CtlMode=0x54bc,HolderContext=0x428,CtxState=0x37c,CtxFlags=0x5b8;constexpr uint32_t CtxBit=0x400000;
constexpr uint64_t PlayerCtxCount=0x202b0,PlayerCtxArray=0x202b8,CtxEntryKind=0xf0;constexpr uint8_t CtxWant=0x1c;constexpr size_t MaxCtx=16;
constexpr uint64_t EntPos=0xc8,EntFwd=0xec;                 // E = the porter entity: f64 x,y,z; f32 forward x,y,z
constexpr uint64_t PadEntries=0x3720,PadEntrySize=0x60,PadTable=0x173f4;constexpr size_t PadCount=0x4a,PadTableLen=235;
constexpr double HeightLimitM=4.0;
constexpr double DefaultAngleDeg=45,ChestM=1.2,MoveEpsM=0.05,PlaceMaxM=1.0e6;

enum class Verb:uint8_t {Reg,At,Clear,Dump,Follow,Gates,Project,Row};
enum class RowMode:uint8_t {Show,Add,Off,Dump,Text,Key,Glyph,Elements,Keycaps};
struct Command {
    Verb verb=Verb::Dump;
    uint32_t id=0,slot=0,label=0,arg5=0;bool flag=false;
    bool all=false;                       // clear all / follow off
    std::optional<Vec3> place;            // game axes
    std::optional<uint32_t> body;         // 0-based index of the drawn other players (reg/at/follow)
    double angleDeg=DefaultAngleDeg;
    RowMode row=RowMode::Show;            // `row`: LABEL FUNCTION [body N RANGE] | off | dump (label in `label`, body in `body`)
    uint32_t function=0;double range=0;
    RowText text{};uint32_t vk=0,rowIndex=0;bool glyphOff=false;
};
// nullopt: not this verb or malformed (the caller prints the usage line).
std::optional<Command> parse(const std::string& line,const std::string& stamp);
const char* usage();
// "" or why a reg command is refused: the special cargo id, a slot outside 0..0x49, a label outside the table's accepted set.
std::string validate(const Command&);
struct Gate {bool lab=false,release=false;};
const char* refusal(const Gate&);   // "" or why not

// The 0x40-byte input block for a place and a cone in degrees.
using Block=std::array<uint8_t,BlockSize>;
Block makeBlock(const Vec3& place,double angleDeg);
// "" when both thunks read as the pinned build and the player system's global holds a pointer.
std::string check(const discovery::Sampler&,mod::ImageBase base);

// The game's calls; injected so the tests run game-free.
struct Native {
    std::function<void(const Block* block,uint32_t id,uint32_t slot,uint32_t label,uint32_t arg5,bool flag)> registerInfo;
    std::function<void(uint32_t id)> unregisterInfo;
    std::function<bool(uint64_t at,float v)> writeF32;                               // one f32 into committed read-write memory
    std::function<bool(const Vec3& point,float limit,float* max)> project;           // 0x26ec300

    std::string unavailable;
};
Native native(const discovery::Sampler&);   // throws off Windows

struct Frame {
    const discovery::Sampler* s=nullptr;mod::ImageBase base={};uint64_t world=0,porter=0;bool inWorld=false;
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
    struct Rec {std::unique_ptr<Block> block;uint32_t slot=0,label=0,arg5=0;bool flag=false;double angleDeg=DefaultAngleDeg;Vec3 place{};std::optional<uint32_t> follow;bool lost=false;};
    std::string gate(const Frame&) const;
    std::vector<std::string> drop(const Frame&,const char* why);
    bool listed(const Frame&,uint32_t id) const;
    std::string put(const Frame&,uint32_t id,Rec& r);   // "" or why the cone could not be written (the record is then unregistered)
    Native n_;bool bound_=false;uint64_t world_=0;
    std::map<uint32_t,Rec> recs_;
};
// What `dump` prints: the list and the selection (separate so a test reads them without the verb).
std::vector<std::string> dumpLines(const discovery::Sampler&,mod::ImageBase base,uint64_t porter,const std::vector<uint32_t>& mine);
// The selector's tests on a record as the game computes them (0x27f3bd9..0x27f3c8e), in floats as the game does: the planar angle
// atan2(-dx,dy) less the porter's heading atan2(-fx,fy) (0x25e48d0), fmod 2*pi, wrapped to [-pi,pi], as a magnitude in radians.
float selectorAngle(double ex,double ey,float fx,float fy,double rx,double ry);
float selectorHeading(float fx,float fy);
// The first index whose entry equals the label (0x27a2030); no match: 0.
uint32_t mapLabel(const uint32_t* table,size_t n,uint32_t label);
// Step 10: the arbitration gate over the 0x4a pad entries (first int32 and the byte at +5 of each).
struct PadEntry {int32_t action=0;uint8_t active=0;};
struct Arbitration {bool accept=false;int first=-1;std::string why;};
Arbitration arbitrate(const std::vector<PadEntry>& d,uint32_t slot,uint32_t mapped);
// `gates`: the read-only gate lines (a `PROMPT gates ...` line per group); `mine` are the mod's record ids.
std::vector<std::string> gatesLines(const discovery::Sampler&,mod::ImageBase base,uint64_t porter,const std::vector<uint32_t>& mine);
// "" when the projection gate's first bytes read as the pinned build.
std::string checkProject(const discovery::Sampler&,mod::ImageBase base);
// The player-action object of a porter entity, vtables checked; why holds what stopped it.
std::optional<uint64_t> actionObject(const discovery::Sampler&,mod::ImageBase base,uint64_t porter,std::string& why);

RowPicture rowPicture(const Frame&);
class RowLab {
public:
    void bind(RowHook h){h_=std::move(h);bound_=true;}
    bool bound() const {return bound_;}
    std::vector<std::string> run(const Command&,const Frame&);
    // Each tick on the game thread: the picture for the hook, and the hook's events as log lines.
    std::vector<std::string> frame(const Frame&);
    bool active() const {return installed_;}
    RowBoard& board(){return board_;}
    void release(){if(installed_&&h_.uninstall)h_.uninstall();installed_=false;}
    // Seconds on a steady clock; a test sets its own.
    std::function<double()> clock;
private:
    RowHook h_;bool bound_=false,installed_=false;uint32_t gen_=0;RowBoard board_;
    // A row that stays refused or stopped is named again every RowRemindS, so a long log still says why it is not drawn.
    std::string still_;double stillSince_=0,stillLast_=0;
    double now() const;
};
}
