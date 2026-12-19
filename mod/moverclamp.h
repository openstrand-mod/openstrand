#pragma once
// Held catchers that walk (octopus, quad): their body kept within a radius of their point by a clamp in the locomotion
// mover's commit (game_offsets.md, "Octopus and quad held at a point"). Build 13300582. In development, 2026-11-25:
// fake tests only.
//
// The whale's OverridePosition is the whale's own (only DSCatcherWhaleComponent's MsgDsNotify compares 0x7e130a54), and
// the quad's MsgPostSkinnedModelUpdate (0x2a4d230) hands no position to a mover; the octopus body component has none.
// What moves an entity that has a LocomotionMover (type 0x4b18d40) is the mover's own MsgPostSkinnedModelUpdate
// 0x23b5660: it takes the animation's displacement (or a requested position), and commits the new position to its owner
// entity under the entity's lock (r14 = *(mover+0x48), 0x23b5b66) at 0x23b5bfe (`vmovups [r14+0xc8],xmm6`: x, y; z from
// xmm7 at 0x23b5c07). install() turns those nine bytes into `call` the padding at 0x23b0102 (`mov r11, thunk; jmp r11`)
// and four nops; the thunk saves the volatile registers, moves x, y back onto the circle of `radius` round the point for
// an entity in the held table, and does the original store. Every other entity is untouched.
// Live ch1 (2026-11-25): the octopus and the quad have no LocomotionMover. The second site is the engine's entity
// transform setter 0x22dff80(E, &transform) (the whale override's, and seven catcher functions' way of placing a body):
// its store `vmovups [rdi+0xc8],xmm0` at 0x22dffb6 (rdi = E from 0x22dff96) becomes a call through padding at 0x22d03bf
// to a second thunk that clamps xmm0's x, y the same way. Both sites share the held table.
#include "bt_layout.h"
#include "codepatch.h"
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>
namespace mod::moverclamp {
constexpr uint64_t Site=0x23b5bfe,Pad=0x23b0102,MoverType=0x4b18d40,OwnerLoad=0x23b5b66;
constexpr std::array<uint8_t,9> SiteBytes{{0xc4,0xc1,0x78,0x11,0xb6,0xc8,0x00,0x00,0x00}};
// The Xbox app's build (docs/design/xbox.md) commits the same x, y, z to the same owner at 0x2420d90 (the map's place of
// 0x23b5bfe), compiled with the owner in rsi (mov rsi,[r14+0x48] at 0x2420d06) and the position in xmm8: `vmovups [rsi+0xc8],xmm8`,
// eight bytes. The thunk takes the build's registers (thunk(fn,xbox)).
constexpr std::array<uint8_t,8> XboxSiteBytes{{0xc5,0x78,0x11,0x86,0xc8,0x00,0x00,0x00}};
constexpr uint64_t SetSite=0x22dffb6,SetPad=0x22d03bf,SetEntityLoad=0x22dff96;
constexpr std::array<uint8_t,8> SetSiteBytes{{0xc5,0xf8,0x11,0x87,0xc8,0x00,0x00,0x00}};   // vmovups [rdi+0xc8],xmm0
// A third writer of an entity's place (2026-11-25, static): 0x22e97f0(component, &transform) sets its owner entity's
// transform (rdi = *(component+0x48) at 0x22e97fa) with the same store `vmovups [rdi+0xc8],xmm0` at 0x22e988f; fifteen
// callers (a catcher notify handler at 0x2a30d3e among them). Its own thunk (setThunk's) through padding at 0x22e0c9b.
// The Xbox build has no such third store: its counterpart of 0x22e97f0 (0x2353190, fourteen callers) compares, then tail-jumps
// into the entity transform setter (0x231fce0, the second site), so the store is the second site's and is clamped there.
constexpr uint64_t OwnerSite=0x22e988f,OwnerPad=0x22e0c9b,OwnerEntityLoad=0x22e97fa;
// Live sc3 (QUADTRACE): the quad's entity always stood where its catcher actor's place (actor+0x28) said, with neither
// site above counting: the actor drives the body. The game actors' transform setter 0x22f8aa0(actor, &transform) (a
// virtual, slot +0x10, of seventeen actor classes: Higgs 0x3e2b738, soldiers, MULEs, ...) copies the place to +0x28 and
// the basis to +0x40. Live sc4 ran a Higgs and soldiers through a detour of the shared function (6d9142a); now only the
// catcher actor class's slot changes: CatcherActorVtable+0x10 (the class whose +0xb8 is the catcher actor setup
// 0x2a0db30) points to setActor(), which does the same copy (0x32 bytes checked first), then clamps +0x28's x, y for an
// actor in the held table (actors and entities share the table: an address is either). Every other actor class still
// calls 0x22f8aa0 itself, and its bytes are not touched.
constexpr uint64_t ActorSet=0x22f8aa0,ActorPlace=game::GameActor::Place,ActorBasis=0x40;
constexpr uint64_t ActorSetSlot=0x10,CatcherActorSetup=0x2a0db30,CatcherSetupSlot=0xb8;
// The object is a catcher actor (its vtable is the catcher actor class's): only those are held by the slot.
bool catcherActor(const discovery::Sampler&,uint64_t actor);
constexpr std::array<uint8_t,0x32> ActorSetBytes{{0xc5,0xf8,0x10,0x02,0xc5,0xf8,0x11,0x41,0x28,0xc5,0xfb,0x10,0x4a,0x10,0xc5,0xfb,0x11,0x49,0x38,0x48,0x83,
    0xc1,0x40,0x48,0x83,0xc2,0x18,0x48,0x3b,0xca,0x74,0x0e,0xc5,0xfc,0x10,0x02,0xc5,0xfc,0x11,0x01,0x8b,0x42,0x20,0x89,0x41,0x20,0xc5,0xf8,0x77,0xc3}};
// The same function on the Xbox build (0x235eeb0, the same slot of the same class): the same copy, the end of the basis found
// through lea rax,[rdx+0x18] (the compare is then with rax, the loads are from it).
constexpr std::array<uint8_t,0x32> XboxActorSetBytes{{0xc5,0xf8,0x10,0x02,0xc5,0xf8,0x11,0x41,0x28,0xc5,0xfb,0x10,0x4a,0x10,0xc5,0xfb,0x11,0x49,0x38,0x48,0x83,
    0xc1,0x40,0x48,0x8d,0x42,0x18,0x48,0x3b,0xc8,0x74,0x0e,0xc5,0xfc,0x10,0x00,0xc5,0xfc,0x11,0x01,0x8b,0x40,0x20,0x89,0x41,0x20,0xc5,0xf8,0x77,0xc3}};
// The setter's copy and the clamp (also what the detour runs): place 24 bytes to actor+0x28, basis 36 bytes to +0x40.
void setActor(uint64_t actor,const uint8_t* transform);
constexpr uint32_t MaxHeld=64;
constexpr double DefaultRadius=10;   // a held boss stays put (live sc3: 80 m let the whale sit by the porter)
bool hold(uint64_t entity,double x,double y,double radius);   // false: the table is full
void release(uint64_t entity);
void releaseAll();
size_t held();
bool holding(uint64_t entity);
bool clamp(uint64_t entity,double* xy);                        // true when it moved x, y
// The entity has a component of LocomotionMover's class (or a derived one, by the type-id range).
bool hasMover(const discovery::Sampler&,uint64_t entity);
std::string verify(const discovery::Sampler&);
// The pinned code of the clamp's sites (build 13300582) with the Xbox app's own bytes: the mover's commit and its owner load, the
// entity setter's store and entity load, the catcher actor setter; and the third writer's two pins, which the Xbox build does
// not have ({"xbox",{}}: absent by design, the clamp's second site covers it there).
const codepins::Table& pinTable();
const codepins::Table& ownerPinTable();
// xbox: the Xbox app's registers (the owner in rsi, the position in xmm8, an eight-byte store), else the pinned build's (r14, xmm6).
std::vector<uint8_t> thunk(uint64_t clampFn,bool xbox=false);
std::vector<uint8_t> setThunk(uint64_t clampFn);   // the setter's: entity rdi, x, y in xmm0
// Where install() writes code and builds its thunks: the game's (install(Sampler&): codepatch's process memory, table
// and arena) or a test's. The seven writes are one codepatch::Group: a write that fails puts back the ones before it,
// newest first, so a failed install leaves no patch live (and installed() false); uninstall() puts them all back.
struct Code {
    codepatch::Memory* memory=nullptr;hotload::PatchTable* table=nullptr;   // null: the game's
    uint8_t* thunks=nullptr;                                                // 1024 bytes, executable
};
void install(discovery::Sampler&,const Code&);   // throws with the reason; nothing changed then
void install(discovery::Sampler&);
void uninstall();
bool installed();
uint64_t clamped();
}
