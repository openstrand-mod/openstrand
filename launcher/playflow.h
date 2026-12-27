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
// Host a game runs this PC's group server. (The two-player lobby over a direct connection is retired: a launcher.ini
// that still says `legacy_lobby=1` is read as any other, and the key is left in the file untouched.)
// For a group server: everyone plays the host's story (starting from the host's save), or each player their own.
enum class Story {Own,Shared};
struct HostSettings {Story story=Story::Own;bool world=false,worldWasSet=false;};   // world: something to play besides the story (the server's rule open_play); worldWasSet: this launcher turned it on
// Reads `host_story` from the [launcher] section. The earlier keys (`group`, `legacy_lobby`) are not read: they say
// nothing about a choice any more.
HostSettings hostSettings(const std::string& ini);
// The rules the host's server still needs for that choice, from what its rules open_play and jobs say now (empty: nothing to change).
std::vector<std::string> worldRules(const HostSettings&,const std::string& openPlay,const std::string& jobs);
std::vector<std::pair<std::string,std::string>> hostPairs(const HostSettings&);   // host_story, host_world, world_was_set
const char* text(Story);                       // "own" / "shared"
std::optional<Story> storyFrom(const std::string&);
// The two choices of the Host page, as the player reads them.
const char* hostLabel(Story);                  // "Shared story", "Each our own story"
std::string hostDescription(Story);            // what that choice does, in a few sentences
std::string primaryLabel(Story);               // the main button when Host is chosen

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
// The save for the game's own online service (docs/design/online-coop.md "Whose save"): a playthrough of its own, made as a copy of the player's ordinary saves and never
// played on a group's server without that service. Any other co-op save holds structures and lost cargo under ids that a group's server, or the host's account, gave them.
constexpr const char* ServiceField="own_service";      // "1" on that playthrough
constexpr const char* ServiceBefore="service_before";  // on it: the playthrough that was active when it was made or chosen
struct ServiceSave {enum What {Ready,Switch,Make} what=Ready;std::string id;};   // Ready: it is the active one. Switch: it is there, `id`. Make: there is none
ServiceSave serviceSave(const playthroughs::Store&);
// A group start without the service while that playthrough is active: `id` is the one to go back to; "" with `leaves` set: there is no other, so this one stops being the service's.
struct ServiceLeave {bool leaves=false;std::string id;};
ServiceLeave serviceLeave(const playthroughs::Store&);

// ---- Joining a group server ---------------------------------------------------------------------------------------------
// The server's two rules (its policy): whether it keeps the host's story save, and who chooses the starting save.
struct Rules {std::string storySave="off",storyStart="players";};
Rules rulesOf(const strand::Policy&);
// `players`: the player's own choice counts. Anything else is the host's rule: `hostDecides` is set.
playthroughs::Start effectiveStart(const Rules&,playthroughs::Start playerChoice,bool* hostDecides=nullptr);
// What describe() found: nothing yet (ok, generation 0), a save, or a reason it failed.
struct Looked {bool ok=false;std::string why;storysave::Meta meta;int64_t next=1;bool hostShared=false;};   // hostShared: the host's launcher says the host plays the group's one shared story (storysave announceStyle)
playthroughs::Offer offerOf(const Looked&);                     // present only for a complete save the server has
// The decision for one join.
struct Plan {
    enum Act {Mine,Take,Ask,Warn} act=Mine;   // Mine: no host save is taken. Take: take it. Ask/Warn: the player chooses, both saves shown
    playthroughs::Decision decision;
    playthroughs::Start start=playthroughs::Start::HostFirst;
    bool hostDecides=false;
    bool serverStory=false;   // the server's own playthrough is the one played (and made when it is not there)
    bool newTogether=false;   // the host has no save here yet but plays the shared story: a first-time joiner starts the group's new story with the host (no download)
    std::string note;         // a plain sentence for the status line; "" when there is nothing to say
};
// `hasOwn`/`mine`/`lastTaken` are those of the server's playthrough (empty when it is not there yet).
Plan planJoin(const Rules&,playthroughs::Start playerChoice,bool hasOwn,const playthroughs::Summary& mine,const std::string& lastTaken,const Looked&);
// The question or the warning, with both saves. `mineName` is the playthrough the player would continue.
std::string askText(const Plan&,const std::string& mineName,int64_t offset=0);
// The name of a playthrough made for a server: the server's own name cleaned (control characters, markup and more than 40
// bytes out), and the short id only when that is empty ("Server 3fa9c2") or a playthrough of that name exists ("Anna's
// server (3fa9c2)"). Display only: the folder id of the playthrough is a random one.
std::string serverStoryName(const std::string& serverName,const std::string& serverId,const std::vector<std::string>& existing);
// What identifies the invite a player joined with, kept with the playthrough (never the key itself): a hash of the group
// key, or of the listed server's path for a server from the public list.
std::string groupHash(uint32_t secret,const std::string& listedPrefix);
// The player's playthrough for a server: the one with that server id and the same invite hash, else one with no hash kept
// yet (made before; `adopt` is set so the caller keeps the hash), else the first with that id but another hash: then
// `mismatch` is set (the server says it is a server this player knows, but the invite is another one).
std::optional<playthroughs::Playthrough> findShared(const playthroughs::Store&,const std::string& serverId,const std::string& hash,bool& mismatch,bool& adopt);
enum class Spoof {None,UseOld,StartNew};   // the answer to the question about a server whose id belongs to another invite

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
// A playthrough made for a New Game together has the extra field new_together (no host save was taken): later joins treat it as one that
// took the host's save, so it continues from the player's own save and the host's first upload never replaces it. `lastTaken` for planJoin.
std::string lastTakenOf(const playthroughs::Store&,const playthroughs::Playthrough&);
struct JoinTarget {std::string serverId,serverName,hash;saves::Account account;std::string from;};   // from: who brought the group's save that is taken instead of the host's ("" the host's)
Joined enactJoin(playthroughs::Store&,const Plan&,Answer,const JoinTarget&,Spoof,
                 const std::function<bool(std::string& bytes,std::string& why)>& fetch);

// The story a joiner's game plays, once the join is carried out (the window's and the headless join both read it before the
// game's config is written): `group` when the active playthrough is this server's shared one (the one the first join made
// and took the host's save into, or one joined before), `shared` when that story is also the group's ONE story (the start
// rule is not "your own always"; the play style may still keep each player's story: main.cpp oneSharedStory). Owner
// decision 2026-11-30: the host's save the first time, then the player's own, both in the group's story.
struct JoinerStory {bool group=false,shared=false;};
JoinerStory joinerStory(const Rules&,const std::optional<playthroughs::Playthrough>& active,const std::string& serverId);

// ---- What the host shares ---------------------------------------------------------------------------------------------
enum class Shared {Uploaded,Unchanged,Waiting,NoSave,RuleOff,Failed};
struct PublishResult {Shared what=Shared::Waiting;std::string message;storysave::Meta meta;};
// One round of sharing, on a worker thread: reads the server's rules, looks at what it keeps, offers the host's newest save
// (storysave::Publisher: two looks that agree, at most once in two minutes while the game runs, at once after it) and
// sends it with the owner key. `newest`/`file` are the host's newest save and its file; empty `newest` is "no save".
PublishResult publishRound(storysave::Publisher&,strand::Target,const storysave::Fetch&,const std::optional<saves::Checkpoint>& newest,
                           const std::filesystem::path& file,int64_t now,bool gameRunning,bool onExit,int64_t offset=0,const json::Value& coverage={});
// Whether a result ends a phase (start, exit): there is nothing more to try for it.
bool settled(Shared);
}
