#pragma once
// The title load as a "load this save" path (config `auto_load`, lab verb `titleload`; docs/reference/features/title-flow.md).
// The game's title load 0x142624A70(app, type, index) loads one save slot as the title menu does; app is the pointer at image+0x7BE6330.
// ContinueLastSave (auto_continue.h) loads the newest save; this names the slot. The call, the splash skip (`skip_logos`, off by
// default: for test copies) and their addresses come from Stranded Together (TrollTaylor/stranded-together@937adbe,
// native/mod/quickstart.cpp, title_wait.cpp), checked against this build. Pure: the spec parse and the splash decision.
#include <cstdint>
#include <optional>
#include <string>
namespace mod::titleflow {
constexpr uint64_t LoadRva=0x2624a70,AppGlobalRva=0x7be6330,SplashVtableRva=0x3e94988,SplashSlot=14,SetFocusRva=0x1b4e7d0,PageFinishedRva=0x1b1eb60,DialogFlagRva=0x5558f78;
struct Spec {uint32_t type=0,index=0;};
// "TYPE INDEX" (decimal, one space or comma between): type 0..15, index 0..999. Empty or malformed: nothing (no hard refusal, a warning).
std::optional<Spec> parse(const std::string&);
// The splash's update, from state 0 with the next state 1, with no dialog open: the logos are skipped once.
bool skipSplash(bool enabled,int state,int next,bool dialogOpen);
}
