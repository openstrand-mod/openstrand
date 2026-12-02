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
//   prompt row key VK                H only, action row: Windows VK 0x48 -> EKeyCode 0x6b; binding tag 2 (tag 1 is mouse).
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
#include "discovery.h"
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
using Vec3=std::array<double,3>;
// The pinned functions: `RegisterRva` and `UnregisterRva` are one-jump thunks (the first to 0x26e9ae0, the second to 0x26ead80).
constexpr uint64_t RegisterRva=0x26e6fb0,UnregisterRva=0x26e75a0,RegisterBodyRva=0x26e9ae0,UnregisterBodyRva=0x26ead80,ProjectRva=0x26ec300;
constexpr uint64_t PlayerSystemGlobal=0x7be7980,ListCount=0x206a0,ListCapacity=0x206a4,ListArray=0x206a8;
// The pinned bytes of the two thunks (movzx eax,[rsp+0x30]; mov [rsp+0x30],al; jmp 0x26e9ae0 / jmp 0x26ead80).
constexpr uint8_t RegisterBytes[]={0x0f,0xb6,0x44,0x24,0x30,0x88,0x44,0x24,0x30,0xe9,0x22,0x2b,0x00,0x00};
constexpr uint8_t UnregisterBytes[]={0xe9,0xdb,0x37,0x00,0x00};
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
constexpr uint64_t ControllerVtable=0x3d6f488,StateVtable=0x3d82348,ActionVtable=0x3d82080;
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
constexpr size_t MaxRowText=256;
using RowText=std::array<uint16_t,MaxRowText+1>;
std::optional<RowText> rowText(const std::string& hex);
std::optional<uint32_t> rowKey(uint32_t vk);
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
std::string check(const discovery::Sampler&,uint64_t base);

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
    struct Rec {std::unique_ptr<Block> block;uint32_t slot=0,label=0,arg5=0;bool flag=false;double angleDeg=DefaultAngleDeg;Vec3 place{};std::optional<uint32_t> follow;bool lost=false;};
    std::string gate(const Frame&) const;
    std::vector<std::string> drop(const Frame&,const char* why);
    bool listed(const Frame&,uint32_t id) const;
    std::string put(const Frame&,uint32_t id,Rec& r);   // "" or why the cone could not be written (the record is then unregistered)
    Native n_;bool bound_=false;uint64_t world_=0;
    std::map<uint32_t,Rec> recs_;
};
// What `dump` prints: the list and the selection (separate so a test reads them without the verb).
std::vector<std::string> dumpLines(const discovery::Sampler&,uint64_t base,uint64_t porter,const std::vector<uint32_t>& mine);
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
std::vector<std::string> gatesLines(const discovery::Sampler&,uint64_t base,uint64_t porter,const std::vector<uint32_t>& mine);
// "" when the projection gate's first bytes read as the pinned build.
std::string checkProject(const discovery::Sampler&,uint64_t base);
// The player-action object of a porter entity, vtables checked; why holds what stopped it.
std::optional<uint64_t> actionObject(const discovery::Sampler&,uint64_t base,uint64_t porter,std::string& why);

// ---- the direct HUD row (research "R3", "R4") ----
// The call at RowSite (inside 0x27da050) is `call 0x27d1460` with the pad operator P in rcx; the mod's function calls it, then adds
// its row. RowStub is twelve 0xcc padding bytes before 0x27da050 that hold `mov rax,hook; jmp rax`.
constexpr uint64_t RowSite=0x27da09b,RowProducer=0x27d1460,RowStub=0x27da044;
// 0x27da094..0x27da09f: mov rcx,[rbx+0x420]; call rel32 (target 0x27d1460).
constexpr uint8_t RowSiteBytes[12]={0x48,0x8b,0x8b,0x20,0x04,0x00,0x00,0xe8,0xc0,0x73,0xff,0xff};
constexpr uint8_t RowProducerBytes[8]={0x40,0x55,0x53,0x56,0x48,0x8d,0xac,0x24};
// The game's row helpers, pinned by their first bytes: 0x30495b0 add(A,i,header24), 0x3046810/30/50 availability/executed/feedback
// (A,i,u8), 0x3046870 progress (A,i,f32), 0x302fe70 remove (A,i).
constexpr uint64_t RowAdd=0x30495b0,RowAvail=0x3046810,RowExec=0x3046830,RowFeedback=0x3046850,RowProgress=0x3046870,RowRemove=0x302fe70;
constexpr uint8_t RowAddBytes[16]={0x40,0x57,0x48,0x83,0xec,0x20,0x83,0xb9,0x20,0x02,0x00,0x00,0x00,0x49,0x8b,0xf8};
constexpr uint8_t RowAvailBytes[18]={0x83,0xfa,0x08,0x7d,0x0c,0x48,0x63,0xc2,0x48,0xc1,0xe0,0x06,0x44,0x88,0x44,0x08,0x49,0xc3};
constexpr uint8_t RowExecBytes[18]={0x83,0xfa,0x08,0x7d,0x0c,0x48,0x63,0xc2,0x48,0xc1,0xe0,0x06,0x44,0x88,0x44,0x08,0x4a,0xc3};
constexpr uint8_t RowFeedbackBytes[18]={0x83,0xfa,0x08,0x7d,0x0c,0x48,0x63,0xc2,0x48,0xc1,0xe0,0x06,0x44,0x88,0x44,0x08,0x4b,0xc3};
constexpr uint8_t RowProgressBytes[15]={0x83,0xfa,0x08,0x7d,0x23,0xc5,0xf8,0x57,0xc0,0xc5,0xf8,0x2f,0xc2,0x77,0x0c};
constexpr uint8_t RowRemoveBytes[16]={0x83,0xfa,0x08,0x7d,0x57,0x45,0x33,0xc9,0x48,0x63,0xd2,0x48,0xc1,0xe2,0x06,0x48};
// U = *(image+HudGlobal), A = *(U+HudActionSource): eight rows from A+0x20, stride 0x40; A+0x220 is the source mode (non-zero: special).
constexpr uint64_t HudGlobal=0x7c00128,HudActionSource=0x58,RowsAt=0x20,RowStride=0x40,ActSpecialMode=0x220;constexpr int RowCount=8;
// Offsets inside a row: the 0x24-byte header (token, action, label, two 0xc descriptors {source u8, function u32 at +4, style u32 at +8}) then the state.
constexpr uint64_t RowToken=0x00,RowAction=0x04,RowLabelAt=0x08,RowDesc1=0x0c,RowDesc2=0x18,RowProgressAt=0x24,RowActive=0x28,RowAvailable=0x29,RowExecuted=0x2a,RowFeedbackAt=0x2b;
// The pad operator P: the producer draws only while *(*(P+0x1158)+0x5369)!=0, and reads the input source from *(*(P+0x1158)+0x3d10)+5 (a null device gives 7).
constexpr uint64_t PadInput=0x1158,InputDevice=0x3d10,PlayByte=0x5369,InputSourceAt=5;
constexpr uint8_t SourceNone=7;constexpr uint32_t FunctionNone=0xffffffffu,MaxFunction=0x14a,ModToken=0x4f535201u;
constexpr uint32_t DetailsToken=0x4f535202u;
constexpr size_t HeaderSize=0x24,MaxRowBodies=16;constexpr double MaxRangeM=1000,RowConeDeg=45;
using Header=std::array<uint8_t,HeaderSize>;
// The header as 0x302b940 initialises it (both descriptors source 7, function -1, style 0), then token, action, label and the first
// descriptor {source, function, style 0}.
Header makeHeader(uint32_t token,uint32_t action,uint32_t label,uint8_t source,uint32_t function);
// "" or why a row's label (the 0x27a2030 table's accepted set) or function (the EDSFunction range) is refused.
std::string validateRow(uint32_t label,uint32_t function);
// The row to write: the one already holding the mod's token (still active), else the first inactive one; -1: all eight are in use.
int pickRow(const uint8_t active[RowCount],const uint32_t token[RowCount]);
// What the hook asks for (published by the game thread) and sees of the world (refreshed every tick).
struct RowContent {uint32_t label=0,function=0;RowText text{};uint32_t vk=0;bool glyphOff=false;};
struct RowRequest : RowContent {bool on=false,gated=false;uint32_t body=0,gen=0;double range=0;bool details=false;RowContent detail;};
struct RowPicture {bool play=false,porterOk=false;uint64_t world=0;Vec3 pos{};float fwd[2]{};uint32_t bodies=0;Vec3 at[MaxRowBodies]{};};
struct RowSelection {bool ok=false;const char* why="";double dist=0,angleDeg=0;};
// The mod's own selector: body N within range (planar) of the porter and inside the 45 degree cone of the porter's heading.
RowSelection rowSelect(const RowRequest&,const RowPicture&);
struct RowEvent {enum Kind:uint8_t {Showing,Stopped,Refused} kind=Showing;const char* why="";int row=-1;uint32_t label=0,function=0;};
// Requests/pictures and renderer diagnostics cross callbacks under a mutex. The producer's event ring has one writer.
class RowBoard {
public:
    static constexpr unsigned Slots=4,Ring=32;
    void publish(const RowRequest& r){std::lock_guard<std::mutex> l(mutex_);req_=r;}
    void publish(const RowPicture& p){std::lock_guard<std::mutex> l(mutex_);pic_=p;}
    RowRequest request() const {std::lock_guard<std::mutex> l(mutex_);return req_;}
    RowPicture picture() const {std::lock_guard<std::mutex> l(mutex_);return pic_;}
    void inspect(){inspect_.store(true,std::memory_order_release);}
    bool inspecting(){return inspect_.exchange(false,std::memory_order_acq_rel);}
    void keycaps(){keycaps_.store(true,std::memory_order_release);}
    bool keycapping(){return keycaps_.exchange(false,std::memory_order_acq_rel);}
    void report(std::vector<std::string> lines){std::lock_guard<std::mutex> l(mutex_);for(auto& line:lines)if(lines_.size()<128)lines_.push_back(std::move(line));}
    std::vector<std::string> reports(){std::lock_guard<std::mutex> l(mutex_);auto v=std::move(lines_);lines_.clear();return v;}
    void push(const RowEvent& e){const unsigned h=head_.load(std::memory_order_relaxed);if(h-tail_.load(std::memory_order_acquire)>=Ring)return;ring_[h%Ring]=e;head_.store(h+1,std::memory_order_release);}
    bool pop(RowEvent& e){const unsigned t=tail_.load(std::memory_order_relaxed);if(t==head_.load(std::memory_order_acquire))return false;e=ring_[t%Ring];tail_.store(t+1,std::memory_order_release);return true;}
private:
    mutable std::mutex mutex_;RowRequest req_;RowPicture pic_;RowEvent ring_[Ring];std::vector<std::string> lines_;
    std::atomic<bool> inspect_{false},keycaps_{false};std::atomic<unsigned> head_{0},tail_{0};
};
// Renderer item offsets are relative to logic+0x228*i (not the source record).
constexpr uint64_t RowLogicVtable=0x3e438a8,RowUpdate=0x304ae20,RowUpdateSlot=RowLogicVtable+0x58;
constexpr uint64_t RenderStride=0x228,RenderSource=0x80,RenderText=0xd0,RenderCaution=0xd8,RenderGlyph=0x108;
constexpr uint64_t RenderToken=0x238,RenderString=0x258,RenderActive=0x268,TextString=0x150;
constexpr uint64_t TextVtable=0x3f1bc10,ImageVtable=0x3f1bcf0;
constexpr uint64_t StringCtor=0x191ca20,StringRelease=0x191cad0,TextSet=0x3646c40,KeyLookup=0x328eb00,ImageSet=0x363b5f0;
// HUDElement fade opacity / rate; HUDImage draw multiplies its alpha by FadeAt. Neither changes text layout.
constexpr uint64_t FadeAt=0xa8,FadeSet=0x3701b80;
using Fade=std::array<float,2>;
struct RowPin {uint64_t rva;std::array<uint8_t,16> bytes;};
constexpr uint64_t KeyEntryCtor=0x3288ed0,KeyEntryUpdate=0x3297040,KeyPairRelease=0x3289c40;
constexpr uint64_t KeyHelpVtable=0x3e9d108,KeyCodeVtable=0x3e9c410,InputIconVtable=0x3e9c2c8;
extern const std::array<RowPin,10> RenderPins;
std::string checkRowRenderer(const discovery::Sampler&,uint64_t base);
struct RowRenderNative {
    std::function<void(uint64_t,const RowText&)> text;
    std::function<void(uint64_t,uint64_t)> nativeText; // element, address of native WString handle
    std::function<uint64_t(uint64_t,const std::array<uint32_t,4>&)> key; // manager, binding -> normal UITexture
    std::function<void(uint64_t,uint64_t)> image;
    std::function<uint64_t()> extraKey; // only after the checked native H lookup misses, on an owned glyph
    std::function<bool(uint64_t)> hideGlyph; // checked 0x3701b80(image,0,0.0f), committed writable image
    std::function<bool(uint64_t,const Fade&)> restoreFade; // exact saved opacity/rate, committed writable image
};
// Restore BEFORE the original renderer, hide AFTER it. Snapshots are bounded to two images per logical row.
// Cleanup re-reads the item's image pointer, exact types, resource and UUID; it never writes through a stale pointer.
class RowGlyphs {
public:
    void restore(const discovery::Sampler&,uint64_t base,const RowRenderNative&);
    void step(const discovery::Sampler&,uint64_t base,uint64_t logic,const RowRequest&,const RowPicture&,const RowRenderNative&);
    std::vector<std::string> reports(){auto out=std::move(lines_);lines_.clear();return out;}
private:
    struct Saved {uint64_t logic=0,image=0,resource=0,offset=0;std::array<uint8_t,16> uuid{};Fade fade{};};
    std::vector<Saved> saved_;std::array<std::string,2> last_{};std::vector<std::string> lines_;
    void report(unsigned row,const std::string&);
};
// A separate 0x30-byte runtime entry, never inserted into a native hash table. Only its two streaming pairs are native-owned.
using KeyEntry=std::array<uint64_t,6>;
struct KeycapNative {
    std::function<void(KeyEntry&,const std::array<uint32_t,4>&)> construct;
    std::function<void(KeyEntry&,uint64_t)> update; // DSUIInputIconResource
    std::function<void(uint64_t*)> release;        // one pair, reverse construction order
};
class ExtraKeycap {
public:
    ExtraKeycap()=default;
    ExtraKeycap(const ExtraKeycap&)=delete;
    ExtraKeycap& operator=(const ExtraKeycap&)=delete;
    uint64_t step(const discovery::Sampler&,uint64_t base,uint64_t world,const KeycapNative&);
    void sync(const discovery::Sampler&,uint64_t base,uint64_t world,const KeycapNative&);
    void applied(){if(!applied_){report("applied: owned H texture on action row glyph");applied_=true;}}
    void reset(const KeycapNative&); // callback serialized; also before DLL unload
    std::vector<std::string> reports(){auto out=std::move(lines_);lines_.clear();return out;}
private:
    void report(const std::string&);
    KeyEntry entry_{};bool constructed_=false,attempted_=false,loaded_=false,applied_=false;
    std::array<uint64_t,4> epoch_{};std::string last_;std::vector<std::string> lines_;
};
std::array<uint32_t,4> keyboardBinding(uint32_t key);
// Once a valid keyboard table can be read, report its loaded normal keycaps once per hook installation.
class KeycapReport {
public:
    void again(){logged_=false;}
    std::vector<std::string> step(const discovery::Sampler&,uint64_t base);
private:
    bool logged_=false;
};
// Called only after the original renderer update, using fresh pointers; never retains game object pointers.
std::string renderRow(const discovery::Sampler&,uint64_t base,uint64_t logic,const RowRequest&,const RowPicture&,const RowRenderNative&);
std::vector<std::string> rowElements(const discovery::Sampler&,uint64_t base,uint64_t logic);
// The game's row helpers, injected so the tests run game-free.
struct RowNative {
    std::function<void(uint64_t A,int i,const Header&)> add;
    std::function<void(uint64_t A,int i,uint8_t v)> available,executed,feedback;
    std::function<void(uint64_t A,int i,float v)> progress;
    std::function<void(uint64_t A,int i)> remove;
};
// The hook's state, touched only by the thread that runs the producer: once per producer call (after it) with the pad operator P.
class RowShow {
public:
    void step(const discovery::Sampler&,uint64_t base,uint64_t P,const RowRequest&,const RowPicture&,const RowNative&,RowBoard& out);
    bool showing() const {return showing_;}
    int row() const {return index_;}
private:
    bool showing_=false;int index_=-1;const char* refused_=nullptr;uint32_t actionFor_=0xffffffffu,actionGen_=0,action_=0;uint64_t actionP_=0;bool actionOk_=false;
};
// The pinned bytes of the call site, the stub padding (free or already the mod's), the producer and the six helpers; "" or why not.
std::string checkRowSite(const discovery::Sampler&,uint64_t base);
// What `row dump` prints.
std::vector<std::string> rowDumpLines(const discovery::Sampler&,uint64_t base);
// The tick's picture: the porter's place and heading (E+0xc8, E+0xec) and the drawn bodies' feet.
RowPicture rowPicture(const Frame&);
// The hook's installation, injected (Windows: the call site rewritten to the mod's function).
struct RowHook {std::function<std::string(RowBoard&)> install;std::function<void()> uninstall;std::string unavailable;};
RowHook rowHook(const discovery::Sampler&);   // throws off Windows
std::vector<std::string> rowShutdown();         // restores hooks/opacity and returns cleanup reports for the caller's log
constexpr double RowRemindS=60;
class RowLab {
public:
    void bind(RowHook h){h_=std::move(h);bound_=true;}
    bool bound() const {return bound_;}
    std::vector<std::string> run(const Command&,const Frame&);
    // Each tick on the game thread: the picture for the hook, and the hook's events as log lines.
    std::vector<std::string> frame(const Frame&);
    bool active() const {return installed_;}
    RowBoard& board(){return board_;}
    // Seconds on a steady clock; a test sets its own.
    std::function<double()> clock;
private:
    RowHook h_;bool bound_=false,installed_=false;uint32_t gen_=0;RowBoard board_;
    // A row that stays refused or stopped is named again every RowRemindS, so a long log still says why it is not drawn.
    std::string still_;double stillSince_=0,stillLast_=0;
    double now() const;
};
}
