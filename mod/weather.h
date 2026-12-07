#pragma once
// The game's own timed local weather influence (game_offsets.md, "Weather replication follow-up"): rain (0x2e14f60) or
// clear (0x2e14fa0) at a place, keyed by an owner the mod holds, so the game does not save it (its writer keeps only
// ownerless ones). groupweather.h decides where and when; forecast records, the save and story state are never written.
#include "discovery.h"
#include <array>
#include <functional>
#include <optional>
#include <string>
namespace mod::weather {
enum class Mode {None, Rain, Clear};
struct Api {
    // The local map condition at a game-axis position (nothing when unreadable).
    std::function<std::optional<float>(const std::array<double,3>&)> conditionAt;
    // Place or renew the mod's influence (rain or clear) there; false when the game's weather state is missing.
    // slot: which of the mod's influences (each its own owner key, 0..15).
    std::function<bool(Mode,const std::array<double,3>&,float radius,float lifetime,unsigned slot)> influence;
};
// A map condition below Wet is rain (lower is wetter).
constexpr float Wet=-0.5f;
Api nativeApi(discovery::Sampler&);   // Windows, pinned build; throws when the image differs
}
