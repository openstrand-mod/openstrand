#pragma once
// The mod status screen's feature health (docs/design/mod-status-screen.md "Feature health"): per config key a state, a
// reason in one sentence for the player, the time it changed, a "now" text, the failures of the last ten minutes and the
// declared dependency; the one-time notice rule; and the pages built from it (Summary, Problems, On), so the panel only
// draws rows. Portable: no game, no clock of its own (every call that depends on time takes it in milliseconds).
//
//   off          not asked for (config or launcher option)
//   waiting      asked for, needs something first (no server, a parent feature that is off, no story order under way)
//   unavailable  asked for, refused to start (a game function differs, a hook could not be installed)
//   failing      running, but its recent actions fail (FailingAt or more in the last WindowMs)
//   on           asked for and running
// Precedence: off beats everything (nothing was asked for); then unavailable (its own refusal); then waiting (a parent that
// does not run, or its own reason); then failing; else on. A parent that is not on makes its children wait: "needs <title>".
#include <cstdint>
#include <set>
#include <mutex>
#include <string>
#include <vector>

namespace mod::modstatus {
enum class State {Off,On,Waiting,Unavailable,Failing};
const char* stateName(State s);
inline constexpr uint64_t WindowMs=10*60*1000;   // the sliding window of the failure count
inline constexpr unsigned FailingAt=3;           // failures in the window that make a running feature "failing"
inline constexpr size_t MaxRowsPerPage=12;       // rows of a page, headings included

// A declared feature: its config key, the feature it needs (the key of another, or ""), its group on the pages and the
// title used when the launcher's table (featuretext.h) has none for the key.
struct Feature {const char* key;const char* parent;const char* group;const char* title;};
const std::vector<Feature>& registry();
// The title the launcher shows for `key` (featuretext.h), else the registry's, else the key itself.
std::string titleOf(const std::string& key);
std::string groupOf(const std::string& key);   // the registry's group, else the launcher's, else "Other"

struct Entry {std::string key,title,group,parent;State state=State::Off;std::string reason,now;uint64_t since=0;unsigned failures=0;};

// The notice for a feature that has just changed state, or "" when none is due: only on a change to unavailable or failing
// from a state that was not one of them, and once per feature and `reasonId` (the reason, or for failing the kind of failure,
// not its count) in `told`. `keyName` is the status screen's key as the player knows it.
std::string notice(std::set<std::string>& told,const std::string& key,const std::string& title,State from,State to,const std::string& reasonId,const std::string& keyName);
// The key as the player knows it: "F5", "K", "key 200"; "" for 0 (no key). With no key name the notice says "see the log" instead of naming one.
std::string keyLabel(unsigned vk);

class Health {
public:
    void setKeyName(const std::string& name);                              // the key the notices name (F5)
    void ask(const std::string& key,bool asked,uint64_t now);              // from the config; false: off
    void refuse(const std::string& key,const std::string& why,uint64_t now);       // unavailable, and the feature counts as asked for: its start-up turned the config switch off itself
    // The native game call a feature needs is absent or not this build's: a start-up refusal (refuse) in a real game,
    // where the player must be told, but expected in the fake network build, which has no game code; there it says nothing
    // about the feature's health and is not reported as a problem.
    void unsupported(const std::string& key,const std::string& why,uint64_t now);
    void unavailable(const std::string& key,const std::string& why,uint64_t now);   // refused to start; same reason again changes nothing
    void available(const std::string& key,uint64_t now);                   // the refusal is gone
    void waiting(const std::string& key,const std::string& why,uint64_t now);       // "" clears
    void fail(const std::string& key,const std::string& what,uint64_t now);         // one failed action ("a friend's case could not be made")
    void nowText(const std::string& key,const std::string& text);          // what it is doing now, from its own counters
    void tick(uint64_t now);                                               // re-evaluates (the failure window moves with time)
    std::vector<Entry> entries(uint64_t now);                              // every declared feature, in registry order
    std::vector<std::string> takeNotices();                                // notices due since the last call, each once
    std::string json(uint64_t now);                                        // {"problems":N,"features":{"key":{...}}}
private:
    struct Slot {bool asked=false,refused=false;std::string unavailableWhy,waitingWhy,now;std::vector<uint64_t> failed;std::string failKind;
                 State state=State::Off;std::string reasonId,reason;uint64_t since=0;bool seen=false;};
    Slot& slot(const std::string& key);
    void evaluate(uint64_t now);
    std::mutex lock;
    std::vector<std::pair<std::string,Slot>> slots;
    std::set<std::string> told;std::vector<std::string> pending;std::string keyName="F5";
};

// Pages. Rows are what the panel draws, one HUD line each; a heading is never the last row of a page, and a group that
// goes on to the next page repeats its heading with "(continued)".
enum class Tone {White,Yellow,Heading};
struct Row {std::string text;Tone tone=Tone::White;};
struct Page {std::string title;std::vector<Row> rows;};
// What the Summary page says of the server: configured (a group server is named in the config), online (the link to it is up), its kind
// ("Tailscale address", "local network", "internet address"; addressKind), this game's round trip (-1: not known), the players online and
// how many of them are near (-1: not known; the roster's own count).
struct ServerFacts {bool configured=false,online=false;std::string kind;int pingMs=-1,players=-1,near=-1;};
std::string addressKind(const std::string& url);
struct Summary {std::string version;ServerFacts server;std::string mode;};   // "OpenStrand (build ab12)", ..., "shared story"
size_t problemCount(const std::vector<Entry>& entries);   // unavailable and failing
// Summary (1 page), Problems (at least 1: "No problems."), On in this game (at least 1), titles numbered "(2/3)" when a section has several.
std::vector<Page> pages(const std::vector<Entry>& entries,const Summary& summary);

// The screen itself: closed, or open on a page. A press of the key opens page 1 and turns the page; after the last page it closes;
// Escape closes; anything that hides the HUD (a cutscene, loading, the pause menu, photo mode) closes it. Pure: the runtime reads
// the key (a press is an edge, not a held key) and the facts of the game.
struct Screen {bool open=false;size_t page=0;};
struct Input {bool pressed=false,escape=false,allowed=false;};
bool allowedNow(bool inWorld,bool cutscene,bool loading,bool paused,bool photoMode);
Screen step(Screen s,const Input& in,size_t pageCount);
// What the panel draws for page `index` of `count` pages: a header row, the page's rows (a heading in capitals, a warning in the
// yellow markup, the rest plain; a row longer than a line goes on to a second one) and a last row that says which key turns the page or closes (`key` as keyLabel gives it).
constexpr size_t MaxPanelRows=20;   // header, up to 18 lines (a long row goes on to a second line while there is room), the key hint
std::vector<std::u16string> render(const Page& page,size_t index,size_t count,const std::string& key);
}
