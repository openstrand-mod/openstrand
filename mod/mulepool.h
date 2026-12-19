#pragma once
// The MULE manager's actor pool raised at start-up (config `mule_actor_pool`; game_offsets.md, "Can the 256 be raised
// at start-up?"). Build 13300582. In development, 2026-11-25: fake tests only.
//
// The pool's size is two immediates: `mov edx,0x100` at 0x2aedc9e in the manager's constructor 0x2aedb60 (the bitmap
// and the owners array, 0x2aeee70) and at 0x2afc9c6 in its init 0x2afc940 (the entries, 0x2f27650, one heap block of
// n x 0x40). Indices are 32-bit; nothing else assumes 256. Each entry is also appended to the game's object registry
// *(image+0x7bfd940): an inline array of 3000 pointers in a 0x64b0-byte object, followed by the registry's own fields
// (count +0x5dc0, groups +0x5df4.., lock +0x5f10), with no bound check. That registry cannot grow (its fields sit
// right after the array), so the pool may grow only into the registry's free entries: measured 2698 of 3000 used
// live (hw2, 2026-11-25, open ground and a MULE camp, the 256 included), less a margin of 64.
//
// install(n): before the manager and the registry exist (both global slots still null: the proxy starts the mod at
// the renderer's first shader call, which is checked here rather than assumed), both immediates read 0x100 exactly,
// then both become n (clamped to Max). Otherwise nothing is written and the reason is returned.
#include "gamelayout.h"
#include "discovery.h"
#include <cstdint>
#include <string>
namespace mod::mulepool {
constexpr uint64_t CtorImm=0x2aedc9e,InitImm=0x2afc9c6,RegistrySlot=0x7bfd940;
// The Xbox app's build (docs/design/xbox.md): the constructor's `mov edx,0x100` is the same, but the init has the
// entries allocator 0x2f27650 (its only caller) inlined with n=256 as six constants. Each sits where an instruction of
// 0x2f27650 that uses n sits (hand sites of the map's hints): the block's size n*0x40+0x10, the count before the
// entries, the constructor loop, the registry loop, the group's size (registry +0x5e7c) and the registry count
// (+0x5dc0). Their allocator, bitmap and registry read the sizes from fields, as on Steam. imm: the immediate's offset.
struct XboxImm {uint64_t rva;uint8_t imm;bool size;};   // size: the immediate is n*0x40+0x10, else n
constexpr uint64_t PoolBlockSizeAt=0x2f2769e,PoolCountAt=0x2f276cd,PoolConstructorLoopAt=0x2f276d3,PoolRegistryLoopAt=0x2f27708,PoolGroupSizeAt=0x2f27735,PoolRegistryCountAt=0x2f2773c;
constexpr XboxImm XboxInit[]={{PoolBlockSizeAt,1,true},{PoolCountAt,3,false},{PoolConstructorLoopAt,1,false},{PoolRegistryLoopAt,2,false},{PoolGroupSizeAt,6,false},{PoolRegistryCountAt,6,false}};
constexpr uint32_t immFor(const XboxImm& x,uint32_t n){return x.size?n*0x40+0x10:n;}
bool xbox(const discovery::Sampler&);   // the running build is the Xbox app's
constexpr uint32_t Default=256,RegistryCapacity=3000,RegistryUsedMeasured=2698,Margin=64;
constexpr uint32_t Max=Default+RegistryCapacity-RegistryUsedMeasured-Margin;   // 494
uint32_t clamp(uint32_t want);
// Empty when the patch may be written now; else why not.
std::string check(const discovery::Sampler&);
// Writes the size (Windows). Returns "" and the size written in `wrote`, or why nothing was written.
std::string install(discovery::Sampler&,uint32_t want,uint32_t& wrote);
}
