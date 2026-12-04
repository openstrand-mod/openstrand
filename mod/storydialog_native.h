#pragma once
// The game side of storydialog.h: the common dialogue opened without a pause, with up to four buttons, whose OnDecide hands the
// focused button to the mod. Windows only; elsewhere both calls say they cannot.
#include "discovery.h"
#include "storydialog.h"
#include <memory>
namespace mod::storydialog {
// The port for this game build, or null with the reason (a pinned function differs, no Windows).
std::unique_ptr<Port> makePort(const discovery::Sampler&,std::string& why);
// The two handler slots back in the game's tables (module unload and any path that drops the port); true when one was in.
bool restoreSlots();
}
