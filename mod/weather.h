#pragma once
// The game's own timed local weather influence (game_offsets.md, "Weather replication follow-up"): rain (0x2e14f60) or
// clear (0x2e14fa0) at a place, keyed by an owner the mod holds, so the game does not save it (its writer keeps only
// ownerless ones). groupweather.h decides where and when; forecast records, the save and story state are never written.
#include "codepins.h"
#include "discovery.h"
#include <cstdint>
#include <array>
#include <functional>
#include <optional>
#include <string>
namespace mod::weather {
enum class Mode {None, Rain, Clear, Storm};   // Storm: heavier than the game's own rain call (a map condition below -1.5)
struct Api {
    // The local map condition at a game-axis position (nothing when unreadable).
    std::function<std::optional<float>(const std::array<double,3>&)> conditionAt;
    // Place or renew the mod's influence (rain or clear) there; false when the game's weather state is missing.
    // slot: which of the mod's influences (each its own owner key, 0..15).
    std::function<bool(Mode,const std::array<double,3>&,float radius,float lifetime,unsigned slot)> influence;
};
// A map condition below Wet is rain (lower is wetter).
constexpr float Wet=-0.5f;
// The game's weather state W = *(image+Slot); rain and clear are wrappers of Core(W, const double* position, float radius,
// float lifetime, float target, u8 type, void* owner, bool detach) (W's lock +0x69a8, the owned influences +0x90/+0x98).
constexpr uint64_t Slot=0x7bf83b8,RainFn=0x2e14f60,ClearFn=0x2e14fa0,Core=0x2e15df0;
// What rain and clear pass the core: the target condition and the influence's type.
struct CoreArgs {float target=0;uint8_t type=0;bool ok=false;};
CoreArgs coreArgs(Mode);
// The pins of `build` (codepins::buildName). The Xbox app's build compiled its wrappers for their callers (its rain passes
// detach 0, its clear detach 1 and the weather global for any W): the mod calls its core there with the wrappers' arguments
// and detach 0 (a detached influence would be ownerless and saved).
const codepins::Table& pinTable(const std::string& build);
// One influence on W at `position` (16-aligned), keyed by `owner` (non-null), never detached, through what pinTable checks
// on this build. The caller has checked the pins.
void influence(const discovery::Sampler&,Mode,uint64_t w,const double* position,float radius,float lifetime,void* owner);
Api nativeApi(discovery::Sampler&);   // Windows; throws when the image differs
}
