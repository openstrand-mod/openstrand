#pragma once
// The save somebody plays the open server with ("Play online"): the ready-made one with the whole map and all the gear, or their own. The ready-made one is a
// playthrough of its own (playthroughs.h), made the first time from one file beside the releases, and only borrowed for the time online: when the game has
// ended, or before any other start, the playthrough that was active is so again. Portable and game-free (onlinesave_test.cpp); the window carries it out.
// docs/reference/launcher.md "The save for Play online".
#include "playthroughs.h"
#include "update.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
namespace launcher::onlinesave {
inline constexpr const char* Field="online_ready";    // "1" on the playthrough made of the ready-made save
inline constexpr const char* Before="online_before";  // on it: the playthrough it was borrowed from; "" when the player chose it himself (the Playthroughs window)
enum class Pick {Ready,Own};
const char* text(Pick);                               // "ready" / "own": launcher.ini online_save
// Somebody who plays a co-op story already goes on with it until he chooses; everyone else starts with the ready-made one.
Pick pick(const std::string& kept,bool hasStory);
struct Plan {enum What {Stay,Switch,Make} what=Stay;std::string id;};   // Stay: the right one is active. Switch: to `id`. Make: there is none yet
Plan ready(const playthroughs::Store&);
// Back to the playthrough it was borrowed from. Stay: nothing was borrowed. Make: that one is gone and there is no other.
Plan back(const playthroughs::Store&);
bool isReady(const playthroughs::Store&);             // the active one is made of the ready-made save
// Carried out: a playthrough of `file` (a checkpoint signed for any account) for this account, active and borrowed. Nothing is left behind when it fails.
void make(playthroughs::Store&,const saves::Account&,const std::string& file);
void borrow(playthroughs::Store&,const std::string& id);
bool lacks(const playthroughs::Store&,const std::string& id,const saves::Account&);   // it has no save for this account: made while another one was signed in. Then takeHostSave of the file first
bool giveBack(playthroughs::Store&);                  // true: another playthrough is active now

// What somebody comes for ("What are you here for?"): launcher.ini play_as, the game's play_as (../mod/finder.h Came).
struct Way {const char* key;const char* title;const char* text;};
inline constexpr Way Ways[]={
    {"matches","Jobs and matches","F11 shows what is being played now, and you are asked along when somebody starts something."},
    {"deliver","Deliver in peace","Others are around and their roads and ladders help you. F11 opens on deliveries, and nobody asks you along."},
    {"people","Meet people","F11 opens on who is here. Go to them, talk, ride along, play a part in a job somebody made."},
    {"build","Build","F6 flies you over the world: place anything, try it, and everyone here can play it."}};
size_t wayOf(const std::string& key);                 // its place in Ways; 0 for anything else

// The file: one checkpoint of the community 100% set the test saves have too, signed for the placeholder account (tools/make_test_saves.py), an asset of the
// release named here. Never in the repository. It is taken only when size and SHA-256 are these.
struct File {const char* name;const char* tag;const char* sha256;uint64_t size;};
extern const File TheFile;
struct Got {std::string bytes,why;bool asked=false;};   // why: one sentence when there are no bytes. asked: the network was asked
Got get(const std::vector<std::filesystem::path>& folders,const update::Fetch&,const File& =TheFile);   // a copy in one of the folders first
}
