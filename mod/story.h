#pragma once
// The story's saves and the game's save state (story.cpp). The account folder of the copy's own save tree, the newest
// checkpoint on disk (stat only), the game's save state (read-only), and the game's own requests to save and to load a
// slot (game_offsets.md, "Saving and loading on request"). The host's finished-order capture (storyfinish.h) and the
// lab commands use them. Nothing here writes story memory.
#include "codepins.h"
#include "discovery.h"
#include "../launcher/saves.h"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
namespace mod::story {
struct Stamp { std::string folder; int64_t time=0; uint64_t size=0;
    bool operator==(const Stamp& o) const {return folder==o.folder&&time==o.time&&size==o.size;} };

// ---- files (the copy's own save tree only) ----
// The one account folder of the running copy's store (saves.h gameFolder: each store keeps its own), where <data> is the
// folder that holds the mod's folder (the copy's redirected data). Throws when there is none or more than one.
struct Account { std::filesystem::path folder; uint32_t id=0; };   // id: the Steam number, 0 for another store's
Account account(const std::filesystem::path& modFolder,launcher::saves::Store store=launcher::saves::Store::Steam);
launcher::saves::Store storeOf(mod::ImageBase);                    // by the running build's map
std::optional<Stamp> newest(const std::filesystem::path& account);      // stat only
constexpr uint8_t LoadType=1,LoadSlot=0;               // the game's ESaveGameType Manual, ESaveGameSlot Slot0

// ---- the game (Windows only; every address checked against the pinned code before use) ----
struct SaveState { bool readable=false,inGame=false,requests=false,pending=false; uint8_t pendingType=0xff,module=0; };
SaveState readSaveState(const discovery::Sampler&,mod::ImageBase base);        // read-only
// "" when the functions the two requests reach are the running build's (every build, not only Windows), else why not.
// The tables themselves (tests): the functions every build has, and those only the pinned build has.
const mod::codepins::Table& saveSites(bool pinnedOnly);
const mod::codepins::Table& loadSites(bool pinnedOnly);
std::string saveSitesWhy(const discovery::Sampler&);
std::string loadSitesWhy(const discovery::Sampler&);
std::function<void()> nativeSave(discovery::Sampler&);                   // DSCreateSaveGame(Automatic)
// The pause menu's load of a slot. 0: no game running or not a numbered slot; 1: the game does not list that save;
// 2: the game was asked (it still refuses by itself while it cannot load: readSaveState tells).
std::function<int(uint8_t type,uint8_t slot)> nativeLoad(discovery::Sampler&);
}
