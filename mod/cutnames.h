#pragma once
// Names for the cutscenes a player is in, from the story data tables (data/story/, from Stranded Together by TrollTaylor,
// see CREDITS.md): the root of the sequence behind a player's entity (cutstate.h) is looked up in the table of runtime cut
// roots, then in the table of cutscenes. Also the reverse: the name behind the key the cutscene vote says to the server,
// so one player's game can name the cutscene another player is in. Names and numbers only; no game data.
#include "cutstate.h"
#include <cstdint>
#include <string>
namespace mod::cutnames {
struct Name {
    bool known=false;
    std::string name;      // the cutscene's own name (cs02_s00400) or the root's (sqCs02S00400)
    std::string text;      // the root with its class, mission and row, for the log
    int mission=0;         // gl_ld_mission/<id>, 0 unknown
    int cls=-1;            // the root class (st::storycat::RootClass), -1 unknown
    bool story=false;      // a main-story root: the group may follow it; the others are each player's own (deaths, the private room, BB, Knot Space)
};
Name ofRoot(const cutstate::Guid&);
// The name behind a wire key of the vote (keyOf of the id Identify gave a scene with this root); unknown key: known=false.
Name ofKey(int64_t wireKey);
}
