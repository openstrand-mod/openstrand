#pragma once
// The game functions the lab commands and the tow key call themselves, each bound only when its first bytes are the running
// build's own ("" when so, else why not). The Xbox build compiled each with other prologues; the bodies, arguments and
// the offsets they read are the pinned build's (docs/design/xbox.md).
#include "discovery.h"
#include <cstdint>
#include <string>
namespace mod::labpins {
constexpr uint64_t RepFlush=0x237e240,CartLink=0x265a260;
// The rep queue's flush (rep): walks the component's reps at +0x228.
std::string repFlushDiffers(const discovery::Sampler&);
// The catcher control command (command byte): 0 bring at the player, 1 return, 4 force off.
std::string catcherCommandDiffers(const discovery::Sampler&);
// The end-of-fight message to every active catcher (manager, -1, &reason, 0, 0). The Xbox build keeps only that all-catchers
// case (-1) as a function: it takes the manager from its global and ignores the first two arguments.
std::string catcherEndDiffers(const discovery::Sampler&);
// The cart's link routine (cart entity, puller entity, false).
std::string cartLinkDiffers(const discovery::Sampler&);
}
