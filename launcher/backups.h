#pragma once
// The folders under <data>\backups that the launcher's **Back up** button makes, and how many it keeps (docs/players/test-saves.md,
// "Backing up co-op saves"). Portable and game-free (backups_test.cpp).
//
// - A backup is copied to `<name>.partial`, given the marker file `openstrand-backup.json`, and renamed to `<name>`: a copy that
//   fails or is cut off leaves no folder that looks finished.
// - The newest `Keep` backups stay. "Newest" is the marker's sequence number (one more than the highest of the folders that
//   carry the marker), never the clock: a clock set wrong once does not make a fresh backup look old.
// - Only a folder that carries the marker (an unfinished copy that died before the marker holds only the save trees the backup
//   copies, and goes too), is named like a backup and is not a link is ever removed. Everything else in
//   `backups\` stays whatever its name: the folders that hold the co-op saves a copy, a test save or a repair moved aside
//   (`before-import-*`, `before-test-save-*`, `before-save-repair-*`), and the backups of earlier launchers.
//
// Idea from Stranded Together (native/launcher/core/core_sandbox.cpp BackupHostSaves@937adbe: the `.partial` rename, the
// sequence number and the marker); re-written here.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace launcher::backups {
inline constexpr int Keep = 5;                              // the newest backups that stay
inline constexpr const char* Marker = "openstrand-backup.json";
inline constexpr const char* Product = "openstrand-backup";

// One folder of `backups\`, as read.
struct Entry {
    std::string name;      // the folder's name, with ".partial" if it has it
    bool marker = false;   // carries a valid marker of ours
    uint64_t seq = 0;      // the marker's sequence number
    bool link = false;     // a symbolic link, junction or other reparse point
    bool directory = true;
    bool ownShape = false; // an unfinished copy with nothing in it but the save trees the backup copies (no marker written yet)
};

// The names the launcher gives: epoch seconds, then "-2", "-3" ... for a second backup in the same second.
bool stampName(const std::string& name);
// "<stamp>.partial" for a stamp name.
bool partialStampName(const std::string& name);
// The marker's text for a finished backup, and its sequence number back ("" / false when it is not ours).
std::string markerText(const std::string& name, uint64_t seq, int64_t time);
bool parseMarker(const std::string& text, uint64_t& seq);
// One more than the highest sequence number among the folders that carry a marker (1 for none): the sequence never repeats
// while a backup with the highest number is kept.
uint64_t nextSeq(const std::vector<Entry>& entries);
// `<now>`, or `<now>-2` ... when that name or its `.partial` is taken.
std::string newName(const std::vector<Entry>& entries, int64_t now);
// The save trees a backup copies (core.cpp backup()): the only names an unfinished copy of ours holds.
bool saveTreeName(const std::string& name);
// The folders to delete after a backup: unfinished ones of earlier runs (with the marker or holding only save trees), and finished ones of ours beyond
// the newest `keep` (at least 1), oldest sequence first. `protect` is never deleted and counts as one of those kept.
std::vector<std::string> toDelete(const std::vector<Entry>& entries, int keep, const std::string& protect);

// ---- on disk ----
std::vector<Entry> list(const std::filesystem::path& backupsFolder);
struct Made { std::filesystem::path dir; uint64_t seq = 0; std::vector<std::string> removed; };
// Makes `<data>\backups\<name>`: `copy(partialFolder)` fills a folder that does not exist yet (it throws to refuse), then the
// marker is written, the folder renamed, and the surplus removed. Throws what `copy` throws, after removing the unfinished folder.
Made make(const std::filesystem::path& data, int64_t now, const std::function<void(const std::filesystem::path&)>& copy, int keep = Keep);
}
