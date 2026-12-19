#pragma once
// A held whale kept within a radius of its point: a clamp on the position the whale hands its mover (game_offsets.md,
// "A whale held at a point"). Build 13300582. In development, 2026-11-25: fake tests only.
//
// The whale's OverridePosition (bossapi.h whaleAnchor) puts the whale back at its point each update, but live (wh4) all
// three held whales reached the porter once they attacked. The whale's MsgPostSkinnedModelUpdate 0x2a50f10 hands the
// mover its next absolute position at 0x2a512bf (`call [rax+0x68]`, rcx = the mover r15, rdx = &transform, the whale
// component in rsi from 0x2a50f38 to there). install() turns the nine bytes at 0x2a512b9 (`mov rcx,r15; vzeroupper;
// call [rax+0x68]`) into `call` the padding at 0x2a513ef (`mov r11, thunk; jmp r11`) and four nops; the thunk saves
// the argument registers, calls clamp(whale, transform) and then does what the nine bytes did (the mover returns past
// the nops). clamp() moves the position back onto the circle of `radius` metres round the point (horizontally) only
// for a whale component in the held table; every other whale and every other mover call is untouched.
// The Xbox app's build (docs/design/xbox.md) keeps the same call (0x2b5f543 there, image.h's map) with other registers:
// the mover in r14 (`mov rcx,r14`), the whale component in rbx (0x2b5f1a8 `mov rbx,rcx`); its padding is the gap at
// 0x2b5c3e3 (13 bytes of int3 after the function that ends there). The thunk takes the build's registers.
#include "codepatch.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>
namespace mod::whaleclamp {
constexpr uint64_t Site=0x2a512b9,Pad=0x2a513ef;
constexpr std::array<uint8_t,9> SiteBytes{{0x49,0x8b,0xcf,0xc5,0xf8,0x77,0xff,0x50,0x68}};
constexpr std::array<uint8_t,9> XboxSiteBytes{{0x49,0x8b,0xce,0xc5,0xf8,0x77,0xff,0x50,0x68}};   // mov rcx,r14; vzeroupper; call [rax+0x68]
constexpr uint64_t ComponentLoad=0x2a50f38;
constexpr uint32_t MaxHeld=64;
constexpr double DefaultRadius=80;   // the research's margin for a 100 m bound; a porter inside it is still reached
// The held table (game thread writes, job threads read).
bool hold(uint64_t whale,double x,double y,double z,double radius);   // false: the table is full
void release(uint64_t whale);
void releaseAll();
size_t held();
// The clamp itself: position = three doubles. True when it moved it.
bool clamp(uint64_t whale,double* position);
std::string verify(const discovery::Sampler&);   // "" when the site and the padding read as pinned
// xbox: the Xbox app's registers (the whale component rbx, the mover r14), else the pinned build's (rsi, r15).
std::vector<uint8_t> thunk(uint64_t clampFn,uint64_t returnSite,bool xbox=false);
// Where install() writes code and builds its thunk: the game's (install(Sampler&): codepatch's process memory, table and
// arena) or a test's. The two writes are one codepatch::Group: a write that fails puts back the one before it, so a
// failed install leaves no patch live (and installed() false); uninstall() puts them both back.
struct Code {
    codepatch::Memory* memory=nullptr;hotload::PatchTable* table=nullptr;   // null: the game's
    uint8_t* thunks=nullptr;                                                // executable, at least the thunk's size
};
void install(discovery::Sampler&,const Code&);
void install(discovery::Sampler&);   // throws with the reason; nothing changed then
void uninstall();
bool installed();
uint64_t clamped();                  // how many positions were moved back
}
