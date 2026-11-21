#pragma once
#include <string>

namespace launcher {
struct Session;
// Additional group-play config keys, enabled by the player's experimental setting.
// Token readers need the notice token; body interactions need the broadcast relay and visible players.
std::string groupFeaturesConfig(const Session&);
}
