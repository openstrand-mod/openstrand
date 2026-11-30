#pragma once
// The Play page's rules without a window: what "Host a game" starts, which save a player joins a server with, what the host
// shares, and the words for all of it. The window (main.cpp) only carries the answers out. Portable and game-free
// (playflow_test.cpp). Design: docs/reference/launcher.md "Playthroughs on the Play page".
#include "playthroughs.h"
#include "saves.h"
#include "storysave.h"
#include "strand.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace launcher::playflow {
// ---- What "Host a game" starts -------------------------------------------------------------------------------------
// Group: this PC runs the group server (the default). Legacy: the two-player lobby over a direct connection.
enum class Mode {Group,Legacy};
// For a group server: everyone plays the host's story (starting from the host's save), or each player their own.
enum class Story {Own,Shared};
struct HostSettings {Mode mode=Mode::Group;Story story=Story::Own;};
// Reads `legacy_lobby` and `host_story` from the [launcher] section. A launcher.ini of the version that had the group
// server as a check box (`group`) keeps what its player had: `group=0` (the lobby) is the legacy choice, `group=1` or no
// key (a fresh install) is the group server. The new key wins when both are there.
HostSettings hostSettings(const std::string& ini);
std::vector<std::pair<std::string,std::string>> hostPairs(const HostSettings&);   // legacy_lobby, host_story
const char* text(Story);                       // "own" / "shared"
std::optional<Story> storyFrom(const std::string&);
// The three choices of the Host page, as the player reads them.
const char* hostLabel(Mode,Story);             // "Shared story", "Each our own story", "Two players, direct connection (legacy)"
std::string hostDescription(Mode,Story);       // what that choice does, in a few sentences
std::string primaryLabel(Mode,Story);          // the main button when Host is chosen

// ---- Words for saves and playthroughs ---------------------------------------------------------------------------------
std::string playTime(int64_t seconds);                          // "0:27:51"; "" when negative
std::string dateText(int64_t unix,int64_t offsetSeconds=0);     // "2026-11-30 21:04" in the given offset from UTC; "" when 0
// "Playing: <name> - <place>, 0:27:51"; without a save "Playing: <name> - no save yet". Nothing is changed by reading it.
std::string playingLine(const playthroughs::Playthrough& active,const playthroughs::Summary& newest);
std::string kindText(playthroughs::Kind);                       // "own story" / "shared story"
std::string startText(playthroughs::Start);                     // the player's choice of a shared playthrough
const std::vector<playthroughs::Start>& startChoices();         // in the order of the drop-down
// One row of the playthrough list: name, kind, place and play time of its newest save, when it was last played.
std::string listRow(const playthroughs::Playthrough&,const playthroughs::Summary& newest,bool active,int64_t offset=0);
// What the list says about the selected playthrough.
std::string detailText(const playthroughs::Playthrough&,const playthroughs::Summary& newest,bool active,size_t historyCount,int64_t offset=0);
// One save as the question and the warning show it: title, place, play time and date, on lines.
std::string saveLines(const playthroughs::Summary&,int64_t offset=0);
// Why the game must not start: the store cannot be used, or a switch failed. "" when nothing stands in the way.
std::string startBlocker(const playthroughs::Store&);

// ---- Joining a group server ---------------------------------------------------------------------------------------------
// The server's two rules (its policy): whether it keeps the host's story save, and who chooses the starting save.
struct Rules {std::string storySave="off",storyStart="players";};
Rules rulesOf(const strand::Policy&);
// `players`: the player's own choice counts. Anything else is the host's rule: `hostDecides` is set.
playthroughs::Start effectiveStart(const Rules&,playthroughs::Start playerChoice,bool* hostDecides=nullptr);
// What describe() found: nothing yet (ok, generation 0), a save, or a reason it failed.
struct Looked {bool ok=false;std::string why;storysave::Meta meta;int64_t next=1;};
playthroughs::Offer offerOf(const Looked&);                     // present only for a complete save the server has
// The decision for one join.
struct Plan {
    enum Act {Mine,Take,Ask,Warn} act=Mine;   // Mine: no host save is taken. Take: take it. Ask/Warn: the player chooses, both saves shown
    playthroughs::Decision decision;
    playthroughs::Start start=playthroughs::Start::HostFirst;
    bool hostDecides=false;
    bool serverStory=false;   // the server's own playthrough is the one played (and made when it is not there)
    std::string note;         // a plain sentence for the status line; "" when there is nothing to say
};
// `hasOwn`/`mine`/`lastTaken` are those of the server's playthrough (empty when it is not there yet).
Plan planJoin(const Rules&,playthroughs::Start playerChoice,bool hasOwn,const playthroughs::Summary& mine,const std::string& lastTaken,const Looked&);
// The question or the warning, with both saves. `mineName` is the playthrough the player would continue.
std::string askText(const Plan&,const std::string& mineName,int64_t offset=0);
// The name of a playthrough made for a server: "Server 3fa9c2" (the server's own id, never a name a server gives itself).
std::string serverStoryName(const std::string& serverId);

// The player's answer to Ask and Warn (Take is also the answer when the plan is to take).
enum class Answer {Take,Mine,Cancel};
struct Joined {
    bool start=false;            // the game may start; false: nothing was started and nothing the player did not ask for was changed
    std::string status;          // one plain sentence for the Play page
    std::string playthrough;     // the playthrough that is active now
};
// Carries the plan out with the store: finds or makes the server's playthrough, switches to it and takes the host's save
// (`fetch` downloads it first, so a failed or cancelled download changes nothing). Every failure is a plain sentence in
// `status` and `start` false; a switch that went wrong is put back. Never starts when the store cannot be used.
Joined enactJoin(playthroughs::Store&,const Plan&,Answer,const std::string& serverId,uint32_t account,
                 const std::function<bool(std::string& bytes,std::string& why)>& fetch);

// ---- What the host shares ---------------------------------------------------------------------------------------------
enum class Shared {Uploaded,Unchanged,Waiting,NoSave,RuleOff,Failed};
struct PublishResult {Shared what=Shared::Waiting;std::string message;storysave::Meta meta;};
// One round of sharing, on a worker thread: reads the server's rules, looks at what it keeps, offers the host's newest save
// (storysave::Publisher: two looks that agree, at most once in two minutes while the game runs, at once after it) and
// sends it with the owner key. `newest`/`file` are the host's newest save and its file; empty `newest` is "no save".
PublishResult publishRound(storysave::Publisher&,strand::Target,const storysave::Fetch&,const std::optional<saves::Checkpoint>& newest,
                           const std::filesystem::path& file,int64_t now,bool gameRunning,bool onExit,int64_t offset=0);
// Whether a result ends a phase (start, exit): there is nothing more to try for it.
bool settled(Shared);
}
