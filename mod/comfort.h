#pragma once
// The normal game with only the comfort switches (docs/design/comfort-mode.md): what a player may have on while the game runs as it is, with
// its own saves and its own online service. Everything about it is here and small on purpose: comfort.dll, which has these switches and nothing
// else in it, and the proxy, which loads it only after this parser took its file.
//
// The file (comfort.json) is one flat object of the keys below. Any other key, known to the mod or not, a key twice, another type or a
// value outside the list refuses the whole file: a list that is half understood is not applied.
#include "cargolabels.h"
#include "flow.h"
#include <string>
namespace mod::comfort {
struct Settings {
    bool btCamera=false,tips=false,results=false,loadingWait=false;flow::Scenes scenes=flow::Scenes::Off;cargolabels::Show labels=cargolabels::Show::All;
    bool any() const {return btCamera||tips||results||loadingWait||scenes!=flow::Scenes::Off||labels!=cargolabels::Show::All;}
};
constexpr const char* Keys[]={"skip_bt_camera","hide_tips","skip_results","skip_loading_wait","skip_scenes","cargo_labels"};   // the mod's own names for them
constexpr size_t FileMax=1024;
Settings parse(const std::string& json);          // throws std::runtime_error with the reason
std::string text(const Settings&);                // the file: only what is on
// "no camera swing at BTs, loading screens": what is on, for the log and the launcher. Empty: nothing.
std::string words(const Settings&);
}
