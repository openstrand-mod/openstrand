#pragma once
// Other players' poses on bodies that have no pose handlers: one detour on the game's SkinnedModel animate function
// (docs/design/character-choice.md 3.5, backend B). posehook.h wraps the per-entity MsgModifyAnimatedPose handlers; the
// game's resident Sam double has none (log: "no pose handlers"), and a cutscene actor will not either. Every model's
// update goes through animate(sm, dt) (0x23aa540); its tail turns the local joints of the pose just made into model
// matrices (0x1d8aa20) and bounds (0x1d8a660). The detour calls the original first; for a model that is registered here
// it then writes the pose of its player over the local joints of that pose and calls the same two functions for it.
//
// Ported with permission from Stranded Together (TrollTaylor/stranded-together@781ee2a): native/mod/real_body.cpp (the
// animate hook, the header checks, the latch, the forced update) and docs/real-partner-body.md section 3. The addresses
// are theirs and checked against this build (mod/game_offsets.md, "SkinnedModel animate hook").
//
// A SkinnedModel: +0x48 its entity, +0x170 two poses of 0x70 bytes, +0x250 the index of the one being made (0 or 1), +0x2e0
// the bounds box, +0x308 the bone boxes, +0x338 bounds on. A pose: +0x20 its Skeleton, +0x28 state (4: model matrices
// done), +0x30/+0x38 the local joints (0x30 bytes each: rotation xyzw, translation xyz w, scale xyz w), +0x40/+0x48 the
// model matrices (0x40 each).
//
// What the detour does, in order, for a model of the table: vtable is SkinnedModel's and +0x48 is the registered entity
// (the game may have freed the model and given its memory to another); the pose header says the registered skeleton,
// state 4 and exactly the registered joints and matrices; the board has a whole pose for the entity; the local joints are
// read, the pose written over them (charfit.h: the rotation of every joint the pose sets, on the short way round, faded by
// the pose's weight; the hips translation times the body's fit ratio; a latched body's own translations and scales), and
// written back; then matrices and bounds. Anything wrong skips the whole write and is counted. Memory goes through
// Env::read/write (ReadProcessMemory/WriteProcessMemory in the game: a bad page fails instead of faulting). The detour
// never logs, allocates or locks: atomics only.
//
// The table is a few slots (animpose_slots, default 128) of atomics. add() fills a free slot and publishes its model last;
// remove() takes the model out and waits (bounded) until no detour is inside the slot, so the registration's data is never
// read while it changes and the entity may go once it returns true. A body that finds no slot simply keeps its controls
// and is counted (overflow). Forced updates: the game stops updating a body it does not need (cutscene actors, bodies
// standing still); tick() calls the game's own forced model update (0x239d890) for a registered model the game has not
// animated for `forceMs`, only while the porter is awake.
//
// Pure apart from the Windows install in animpose.cpp: Env gives the memory and the game's functions.
#include "charfit.h"
#include "codepatch.h"
#include "codepins.h"
#include "discovery.h"
#include "enemypose.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace mod::animpose {
// The animation manager's variable setters (AnimationManager_ExportedSet{Bool,Float,Vec3,Vec4}AnimationVariable): each starts
// `test rcx,rcx; je ..; movsxd rax,edx; lea rdx,[rax+rax*2]; shl rdx,4`. Both builds hold the same bytes (the je's offset
// is the function's own), read from both executables.
const codepins::Table& setterPins();
// Whether this build holds the four setters the mod calls.
bool settersOk(const discovery::Sampler&);
// ds.exe RVAs (partner VA minus 0x140000000, the same build 13300582).
constexpr uint64_t Animate=0x23aa540,AnimateTail=0x23aa83a,AnimateTailBoundsCall=0x22,ModelMatrices=0x1d8aa20,Bounds=0x1d8a660,ForcedUpdate=0x239d890;
constexpr uint64_t PoseGetter=0x23a0740,SkinnedModelVtable=0x3d0adb8,SkinnedModelSlot0=0x23a0950,PoseGetterSlot=0x70;
// The animate prologue's whole instructions (push rbp; sub rsp,0xf0; lea rbp,[rsp+0x20]): none is rip-relative. The Xbox
// app's compile (docs/design/xbox.md) saves more registers first: push rbp/rdi/r12/r14/r15; sub rsp,0x1d0 is 16 bytes,
// none rip-relative either. entryBytes(): the running build's.
constexpr size_t EntryBytes=14,EntryBytesXbox=16,EntryBytesMax=16;
size_t entryBytes(const discovery::Sampler&);
namespace layout {
constexpr uint64_t Entity=0x48,Poses=0x170,PoseIndex=0x250,Aabb=0x2e0,BoneBoxes=0x308,BoundsOn=0x338,PoseBytes=0x70;
constexpr uint64_t Skeleton=0x20,State=0x28,Local=0x30,LocalEnd=0x38,Matrices=0x40,MatricesEnd=0x48;
constexpr int32_t StateModel=4;
constexpr size_t JointBytes=0x30,MatrixBytes=0x40;
}
constexpr size_t JointsMax=enemypose::EntryJointsMax;
constexpr size_t SlotsDefault=128,SlotsMax=512;
constexpr uint32_t ForceMsDefault=100,DrainMs=50;

// The pinned sites: prologues of the five functions, the tail's bytes (the two calls), checked by their bytes; the two call
// targets and the vtable slots are checked by value in verifyPins.
const codepins::Table& pins();
// "" when this build's bytes are the pinned ones (prologue, tail, the two call targets, the vtable's slot 0 and the pose
// getter slot), else why not. Portable, read only.
std::string verifyPins(discovery::Sampler&);

// The game's memory and functions as the detour sees them. read/write: false when the range is not accessible.
struct Env {
    void* ctx=nullptr;
    bool (*read)(void* ctx,uint64_t at,void* out,size_t n)=nullptr;
    bool (*write)(void* ctx,uint64_t at,const void* in,size_t n)=nullptr;
    void (*matrices)(void* ctx,uint64_t pose)=nullptr;                                   // 0x1d8aa20
    void (*bounds)(void* ctx,uint64_t pose,uint64_t boneBoxes,uint64_t aabb)=nullptr;   // 0x1d8a660
    void (*forced)(void* ctx,uint64_t model)=nullptr;                                    // 0x239d890
    uint64_t vtable=0;                                                                   // SkinnedModel's, rebased
};

// One body to pose. rig.map: one entry per pose joint (charfit::makeRig; identity for a body on Sam's own skeleton);
// fit.ratio scales the hips translation, fit.armSpreadDeg turns rig.arms out (charfit::spreadArm); latch (optional, one frame of `joints` entries of the body's own bind pose):
// every joint's translation and scale are written from it.
struct Registration {
    uint64_t entity=0,model=0,skeleton=0;
    uint16_t joints=0;
    charfit::Rig rig;charfit::Fit fit;
    const charfit::Frame* latch=nullptr;
};
// The identity rig for a body that runs on the pose's own skeleton.
charfit::Rig identityRig(unsigned joints);

struct Counters {
    uint64_t writes=0;          // poses written
    uint64_t refusedCheck=0;    // vtable, entity, header or layout did not match
    uint64_t refusedPose=0;     // no whole pose on the board (torn, none), or one that is not valid
    uint64_t unreadable=0;      // the model's memory could not be read or written
    uint64_t gameUpdates=0;     // animate calls the game made for a registered model
    uint64_t forced=0;          // forced updates the tick made
    uint64_t overflow=0;        // registrations refused: the table was full
    uint64_t drainTimeouts=0;   // removals that found a detour still inside after DrainMs
    uint64_t registered=0;      // slots in use now
};

class Hook {
public:
    Hook(size_t slots,const Env& env,const enemypose::Board& board);
    ~Hook();
    Hook(const Hook&)=delete;Hook& operator=(const Hook&)=delete;
    // Game thread only (add, remove, tick). add: false when the table is full (counted) or the registration is not
    // usable (no entity or model, joints 2..JointsMax, rig shorter than the joints). A model already in the table is
    // replaced (removed, drained, added) when its data changed.
    bool add(const Registration&);
    // The model out of the table, then waits up to waitMs until no detour is inside its slot. True: nobody is inside and
    // none will be (the entity may go); false: a detour was still inside (counted); the slot stays closed and is freed by
    // a later remove() that finds it empty.
    bool remove(uint64_t model,uint32_t waitMs=DrainMs);
    bool has(uint64_t model) const;
    // Closed slots (removed, not registered) a detour is still inside: 0 when every entity removed so far may go.
    size_t busy() const;
    size_t used() const {return used_.load(std::memory_order_acquire);}
    // The game's animation workers, after the original animate returned.
    void afterAnimate(uint64_t model);
    // Forced updates: every registered model the game has not animated for forceMs gets the game's own forced update,
    // only when `awake` (the local porter is not loading or in a cutscene). How many it made.
    size_t tick(uint64_t nowMs,bool awake,uint32_t forceMs=ForceMsDefault);
    Counters counters() const;
    // The poses written and refused for one registered model (false: not in the table).
    bool bodyCounters(uint64_t model,uint64_t& written,uint64_t& refused) const;
    size_t slots() const {return size_;}
    // A body drawn k times its size, whoever moves it (docs/design/wild.md): the scale of its root joint, set after every animation of it, before the
    // matrices are made. 1: its own again. Game thread; false when SizedMax bodies have one already.
    static constexpr size_t SizedMax=128;                // two for every body: the scanner on the shoulder is another
    bool size(uint64_t model,uint64_t entity,float k);
    size_t sized() const {return sizedN_.load(std::memory_order_acquire);}
    void sweep(const std::function<bool(uint64_t model,uint64_t entity)>& there);   // of those that are not there any more nothing is kept. Game thread
private:
    struct Sized {std::atomic<uint64_t> model{0},entity{0};std::atomic<float> k{1};};
    std::array<Sized,SizedMax> sizes_{};std::atomic<size_t> sizedN_{0};
    void resize(uint64_t model);void posed(uint64_t model);
    struct Slot;
    Env env_;const enemypose::Board& board_;
    size_t size_;std::unique_ptr<Slot[]> slots_;
    std::atomic<size_t> high_{0},used_{0};
    std::atomic<uint64_t> forcing_{0};   // the model the tick is forcing now: its animate is not the game's own update
    std::atomic<uint64_t> writes_{0},refusedCheck_{0},refusedPose_{0},unreadable_{0},gameUpdates_{0},forced_{0},overflow_{0},drainTimeouts_{0};
    int run(Slot&,uint64_t model);   // 1 written, -1 refused, 0 nothing to write
    int find(uint64_t model) const;
};

// Windows, game thread, once at start-up: checks the pins, then detours animate (Rax12 jump over its 14 prologue bytes, a
// trampoline in the arena, all or nothing through codepatch::Group). "" on success; otherwise why not (nothing patched).
std::string install(discovery::Sampler&);
void uninstall();
bool installed();
// The hook's table: created by install() with `slots` slots over `board`; null before. The detour uses it.
Hook* hook();
// install() takes these first (the table size and the board the detour reads).
void configure(size_t slots,const enemypose::Board* board);
// The portable half of install(): pins, trampoline piece and the group's patches over `memory`. `detour` is the
// address the entry jumps to; `trampoline` receives the piece (the original prologue, then a jump back). "" on success.
std::string plan(discovery::Sampler&,codepatch::Memory&,codepatch::Arena&,codepatch::Group&,uint64_t detour,uint8_t*& trampoline);
}
