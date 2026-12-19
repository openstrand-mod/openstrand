#pragma once
// Playthroughs: each story a player plays has its own save set. Exactly one is active: its checkpoint folders are the
// files the game sees under redirect-data. The others sit in <data>\playthroughs\<id>\saves\<account>\. Switching moves
// whole checkpoint folders with renames, under a journal that a crash or a full disk cannot leave half done; nothing is
// ever deleted or overwritten (a replaced set goes to history\, a deleted playthrough to trash\). Portable and
// game-free: the window code and the transfer of the host's save only call this API.
// Design and the on-disk layout: docs/reference/launcher.md "Playthroughs".
#include "../common/json.h"
#include "saves.h"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace launcher::playthroughs {
inline constexpr size_t MaxHostSave=16u<<20;   // the same bound as saves::MaxSave
inline constexpr int HistoryKeep=10;            // history entries kept per playthrough (see Store::prune)
inline constexpr size_t NameMax=60;
inline constexpr int IndexFormat=1;

// own: a story the player plays alone. shared: belongs to a group server.
enum class Kind {Own,Shared};
// Which save a shared playthrough starts from: the host's the first time and then the player's own (default for
// shared), the host's every time, always the player's own, or ask each time.
enum class Start {HostFirst,HostAlways,Mine,Ask};
const char* text(Kind);
const char* text(Start);
std::optional<Kind> kindFrom(const std::string&);
std::optional<Start> startFrom(const std::string&);

// What a save says about itself. The header gives the title, a place (the last line of its Detail) and the time of the
// save; the play time is the "H:MM:SS" at the end of the title. A field the header does not give stays at -1 / 0.
struct Summary {bool known=false;std::string title,place;int64_t playSeconds=-1,savedAt=0;};
Summary summaryOf(const std::string& checkpointFile);   // throws when this is not a checkpoint
int64_t playSecondsOfTitle(const std::string& title);    // "... - 28:51:39" -> 103899; -1 when the title does not end so
std::string fingerprint(const std::string& hostFile);   // crc32 and size of the bytes as the host sent them: "1a2b3c4d-244349"

struct Playthrough {
    std::string id,name;                 // id: "p-" and 12 lowercase hex digits, made here, never from other text
    Kind kind=Kind::Own;std::string serverId;   // serverId: letters, digits, '-' and '_' (up to 64), empty for own
    Start start=Start::Mine;
    int64_t created=0,lastPlayed=0;
    Summary last;                        // from the newest save the last time this playthrough was looked at
    std::string hostFingerprint;         // of the host save this playthrough last took ("" = none)
    uint32_t takenAccount=0,takenCrc=0;  // the file that was installed (after re-signing): to tell whether it was played on
    std::string takenEpic;               // ... for an Epic account (its id; takenAccount is 0 then); "" for another account
    std::string takenXbox;               // ... for an Xbox account (its folder name)
    json::Value extra=json::Value::object();   // the stored object as read: fields this version does not know, kept
};

// ---- what to do with the host's offer ----
enum class Choice {UseMine,TakeHost,Ask,WarnMineAhead};
enum class Ahead {Unknown,MineAhead,Equal,HostAhead};
Ahead compare(const Summary& mine,const Summary& host);   // by play time only; Unknown when either is missing
struct Offer {bool present=false;std::string fingerprint;Summary host;};
struct Decision {
    Choice choice=Choice::UseMine;Ahead ahead=Ahead::Unknown;
    bool keepHistory=true;      // takeHostSave always keeps what it replaces; true whenever a take is decided
    bool report=false;          // tell the player what was replaced (a take that replaces progress that was further ahead)
    std::string reason;         // one plain sentence
    Summary mine,host;          // for the question or the warning
};
// `lastTaken`: the fingerprint this playthrough last took. WarnMineAhead = do not take; show both and let the player
// choose (takeHostSave is still available then). Never takes silently when mine is further ahead or not comparable,
// except Start::HostAlways, which takes and sets `report`.
Decision decide(Start start,bool hasOwnProgress,const Offer& offer,const std::string& lastTaken,const Summary& mine);

// ---- the file system the store works through (replaceable: the tests make it fail at any point) ----
struct Fs {
    virtual ~Fs()=default;
    virtual void rename(const std::filesystem::path& from,const std::filesystem::path& to);   // same volume, never over an existing path
    virtual void write(const std::filesystem::path& file,const std::string& bytes);           // atomic replace
    virtual void makeDirs(const std::filesystem::path&);
    virtual void copyTree(const std::filesystem::path& from,const std::filesystem::path& to);
    virtual void removeAll(const std::filesystem::path&);   // only the store's own journal, staging, copies and pruned history
};

struct Config {
    std::filesystem::path data;               // the launcher's data folder: redirect-data/, playthroughs/
    std::function<bool()> gameRunning;        // true or a throw refuse every change to the active saves (required)
    Fs* fs=nullptr;                           // default: the real file system
    std::function<saves::Store()> store;      // whose copy's saves these are (saves.h gameFolder); default Steam's
    std::function<int64_t()> clock;           // unix seconds; default: now
    std::function<std::string()> newId;       // default: random; the result must be a valid id
};

struct TakeResult {
    enum Outcome {Installed,Unchanged} outcome=Installed;
    int moved=0;                // checkpoint folders that went to history
    std::string historyEntry;   // its folder name under history\ ("" when nothing was replaced)
    bool replacedProgress=false;   // the replaced set was not a copy of a host save
};
struct HistoryEntry {std::string name,reason,fingerprintBefore;int64_t time=0;saves::Account account;int folders=0;bool disposable=false;};

class Store {
public:
    explicit Store(Config);
    Store(const Store&)=delete;
    Store& operator=(const Store&)=delete;
    // Reads the index, finishes or rolls back an interrupted change, and on the first run makes 'My co-op story' of the
    // saves that are there (moves nothing). Never throws: a file this version cannot read leaves everything in place
    // and every change refuses with error().
    void open();
    bool busy() const {return running();}            // a game is running (or cannot be told not to): changes to the active saves are refused
    bool ok() const {return loaded;}                 // the index was read: list/get/progress work
    const std::string& error() const {return blocked;}   // non-empty: changes are refused, and why
    const std::string& note() const {return notice;}     // what open() did to an interrupted change, or ""
    bool firstRun() const {return migrated;}

    std::vector<Playthrough> list() const;
    std::optional<Playthrough> get(const std::string& id) const;
    const std::string& active() const {return activeId;}

    // Changes. All throw std::runtime_error with a message for the player; nothing changes when they do.
    std::string create(const std::string& name,Kind kind,const std::string& serverId="",std::optional<Start> start={});   // returns the id; no saves, not active
    void rename(const std::string& id,const std::string& name);
    void setStart(const std::string& id,Start);
    // A short text kept with the playthrough in the index (its `extra`): key lower case letters and '_', value printable, at most 128 bytes.
    void setField(const std::string& id,const std::string& key,const std::string& value);
    std::string field(const std::string& id,const std::string& key) const;
    // Makes `id` the active playthrough: the active set moves to its folder and the chosen set in. Only while no game runs.
    void activate(const std::string& id);
    // Moves the playthrough to playthroughs\trash\; refuses the active one. The saves stay on disk.
    void remove(const std::string& id);

    // The newest save of the playthrough (any account), and whether it has any checkpoint at all.
    bool hasProgress(const std::string& id) const;
    Summary progress(const std::string& id) const;   // the furthest play time over its checkpoints, the newest one's title and place
    void refresh(const std::string& id);             // stores progress(id) in the index (after the game, after a test save or import)

    // The host's checkpoint becomes the newest (and only) save of that playthrough for that account, re-signed for it.
    // What was there goes to history\<time>\. Throws for anything that is not a checkpoint, anything over 16 MB.
    TakeResult takeHostSave(const std::string& id,const saves::Account& account,const std::string& hostFile);
    // Whether the playthrough's save for that account is still exactly the host's save as taken (the one checkpoint, the file's checksum
    // the one kept at the take): nothing of the player's own is saved over it. The mod then puts the player's own look back after the
    // game loads it (the host's save carries the host's colours and worn items).
    bool stillHostCopy(const std::string& id,const saves::Account& account) const;
    // The id of the host save this playthrough's save for that account still is ("" when it is not the host's as taken any more, or none was
    // taken): the take's fingerprint, which names that exact host save. The game's first hello carries it (joiner cargo,
    // docs/design/joiner-cargo.md), so the server puts the host's cargo copy aside once per account and host save.
    std::string hostGeneration(const std::string& id,const saves::Account& account) const;
    // Puts back the set the last takeHostSave replaced (the set now in place goes to history). False: nothing to undo.
    bool undo(const std::string& id,const saves::Account& account);
    std::vector<HistoryEntry> history(const std::string& id) const;   // newest first

    // Where a playthrough's saves are now: the game's own folder for the active one.
    std::filesystem::path setFolder(const std::string& id) const;
    static bool validId(const std::string&);
    static bool validServerId(const std::string&);
    static std::string cleanName(const std::string&);   // control characters out, trimmed, at most NameMax bytes, UTF-8 safe; "" when nothing is left

private:
    struct Step {std::string src,dst;};   // relative to data, '/' separated: a rename of one folder or file
    struct Journal {std::string op;int64_t time=0;size_t done=0;std::vector<Step> steps;std::string active;json::Value patch=json::Value::object();std::vector<std::string> remove;};
    Config cfg;Fs realFs;Fs* fs=nullptr;
    std::vector<Playthrough> items;json::Value raw=json::Value::object();
    bool loaded=false,migrated=false;std::string blocked,notice,activeId;

    std::filesystem::path root() const;
    std::filesystem::path tree() const;
    std::filesystem::path abs(const std::string& rel) const;
    std::string rel(const std::filesystem::path&) const;
    int64_t now() const;
    bool running() const;
    Playthrough* find(const std::string& id);
    const Playthrough* find(const std::string& id) const;
    void requireChange() const;
    void writeIndex();
    void loadIndex(const std::string& text);
    void migrate();
    void writeJournal(const Journal&);
    Journal readJournal() const;
    void moveOne(const std::filesystem::path& from,const std::filesystem::path& to,int64_t stamp);
    void forward(Journal&);
    void rollback(Journal&);
    void finish(Journal&);
    void run(Journal&,bool undoOnFailure);
    void recover();
    void apply(const Journal&);
    void prune(const std::string& id);
    void checkLinks(const std::filesystem::path& setFolder) const;
    void refreshIn(Playthrough&);
    std::string historyName(const std::string& id,int64_t t) const;
};
}
